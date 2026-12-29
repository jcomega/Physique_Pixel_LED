// Tests unitaires de lib/aventure (lave, tank, partie). Sur le Mac : pio test -e native
#include <unity.h>

#include <cmath>
#include <new>
#include <cstdio>
#include <cstring>
#include <functional>
#include <initializer_list>
#include <queue>

#include "aventure_gardes.h"
#include "aventure_jour.h"
#include "nuit.h"
#include "aventure_chenilles.h"
#include "aventure_dessin_lave.h"
#include "aventure_partie.h"
#include "tuiles.h"
#include <vector>

using namespace aventure;
using pixelroad::Commande;
using pixelroad::Monde;
using pixelroad::Sol;

void setUp() {}
void tearDown() {}

namespace {
Monde monde;
Partie partie;
Atelier atelier;
constexpr float DT = 0.02f;
Lieu lieuEn(float x, float y) {
  Lieu l;
  l.x = x;
  l.y = y;
  return l;
}
const Lieu LOIN_DE_TOUT = lieuEn(1e5f, 1e5f);  // cristal hors d'atteinte : pas de lave
// Partie sans base (très loin), le tank au départ du monde
void debuter(uint32_t graine, const Lieu& cristal = LOIN_DE_TOUT) {
  Base b;
  b.x = b.y = b.dx = b.dy = -1e5f;
  partie.commencer(monde, graine, cristal, b);
  const pixelroad::Depart d = monde.depart();
  partie.placer(d.x, d.y, d.angle);
}
bool enCours() { return partie.etat() == Etat::ATTENTE || partie.etat() == Etat::COURSE; }
}  // namespace

// Réveillée, la lave est toujours annoncée, jamais tout près du tank ni hors de sa zone ; l'eau seule l'arrête.
// Éteinte, elle disparaît entièrement
void test_lave_eveillee() {
  static Lave lave, avant;
  monde.initialiser(7, false, true);
  lave.commencer(1, 0, 0);
  static Parcours parcours;
  preparerParcours(monde, 0, 0, parcours, atelier, false);  // le volcan : pas de mur de lave
  lave.garder(0, 0, parcours);
  lave.actualiser(DT, monde, 0, 0, 0, 0);
  const int anneau = lave.nbBrulantes();
  for (int k = 0; k < 100; k++) lave.actualiser(DT, monde, 0, 0, 0, 0);
  TEST_ASSERT_EQUAL(anneau, lave.nbBrulantes());  // immobile tant que le cristal est là
  lave.eveiller();
  for (int k = 0; k < 1500; k++) {
    avant = lave;
    lave.actualiser(DT, monde, 0, 0, 0, 0);
    for (int32_t j = -Lave::N / 2; j < Lave::N / 2; j++)
      for (int32_t i = -Lave::N / 2; i < Lave::N / 2; i++) {
        const Lave::Etat a = avant.etat(i, j), b = lave.etat(i, j);
        if (b == Lave::BRULANTE && a != b) TEST_ASSERT_EQUAL(Lave::ANNONCEE, a);
        if (a == Lave::BRULANTE) TEST_ASSERT_EQUAL(Lave::BRULANTE, b);
        if (b == Lave::EAU) TEST_ASSERT_TRUE(monde.sol((i + 0.5f) * 8, (j + 0.5f) * 8) == Sol::EAU);
        if (b >= Lave::ANNONCEE) TEST_ASSERT_TRUE(hypotf((i + 0.5f) * 8, (j + 0.5f) * 8) < RAYON_ZONE);
      }
  }
  TEST_ASSERT_GREATER_THAN(1000, lave.nbBrulantes());
  lave.eteindre();
  for (int k = 0; k < 1500 && lave.mode() != ModeLave::CALME; k++) lave.actualiser(DT, monde, 0, 0, 0, 0);
  TEST_ASSERT_TRUE(lave.mode() == ModeLave::CALME);
  TEST_ASSERT_EQUAL(0, lave.nbBrulantes());
}

// La fenêtre suit le tank : la lave proche reste à sa place, celle qui sort est oubliée
void test_fenetre() {
  static Lave lave;
  monde.initialiser(7, false, true);
  lave.commencer(1, 0, 0);
  lave.poser(5, -3, Lave::BRULANTE);
  lave.poser(-30, 0, Lave::BRULANTE);
  for (float x = 0; x <= 100; x += 4) lave.actualiser(0, monde, x, 0, 0, 0);
  TEST_ASSERT_TRUE(lave.brule(5 * 8 + 1, -3 * 8 + 1));
  TEST_ASSERT_EQUAL(Lave::RIEN, lave.etat(-30, 0));
  lave.actualiser(0, monde, 0, 0, 0, 0);
  TEST_ASSERT_EQUAL(Lave::RIEN, lave.etat(-30, 0));  // oubliée, même en revenant
  lave.actualiser(0, monde, 50000, -50000, 0, 0);
  TEST_ASSERT_EQUAL(0, lave.nbBrulantes());
}

void test_depart_et_brulures() {
  monde.initialiser(7, false, true);
  debuter(1);
  for (int k = 0; k < 200; k++) partie.actualiser(DT, {});
  TEST_ASSERT_TRUE(partie.etat() == Etat::ATTENTE);  // rien ne commence sans le joueur
  TEST_ASSERT_EQUAL(0, partie.lave().nbBrulantes());
  Commande c;
  c.volant = 1;
  partie.actualiser(DT, c);
  TEST_ASSERT_TRUE(partie.evenements() & EVT_DEPART);
  // Dans la lave : une vie tout de suite, puis une toutes les ameliorations(0).brulure
  const int32_t i = Lave::caseDe(partie.tank().x), j = Lave::caseDe(partie.tank().y);
  for (int32_t dj = -1; dj <= 1; dj++)
    for (int32_t di = -1; di <= 1; di++) partie.laveModifiable().poser(i + di, j + dj, Lave::BRULANTE);
  partie.actualiser(DT, {});
  TEST_ASSERT_EQUAL(VIES - 1, partie.vies());
  for (float t = 0; t < ameliorations(0).brulure - 0.1f; t += DT) partie.actualiser(DT, {});
  TEST_ASSERT_EQUAL(VIES - 1, partie.vies());
  int fins = 0;
  for (float t = 0; t < ameliorations(0).brulure * VIES; t += DT) {
    partie.actualiser(DT, {});
    fins += (partie.evenements() & EVT_FIN) != 0;
  }
  TEST_ASSERT_TRUE(partie.etat() == Etat::FINI);
  TEST_ASSERT_EQUAL(1, fins);
  const float duree = partie.duree();
  partie.actualiser(DT, c);
  TEST_ASSERT_EQUAL_FLOAT(duree, partie.duree());
}

// Jamais dans l'eau ni dans le décor, et jamais coincé : après une conduite au hasard, une des 8
// directions au moins permet de repartir
void test_jamais_coince() {
  uint32_t h = 5;
  auto tirer = [&](uint32_t n) {
    h = h * 1664525u + 1013904223u;
    return (h >> 8) % n;
  };
  int verifies = 0;
  for (int g = 0; g < 12; g++) {
    monde.initialiser(900 + g * 17, false, true);
    debuter(1);
    Commande c;
    for (int k = 0; k < 1500; k++) {
      if (k % 25 == 0) c = {tirer(5) ? 1.0f : -1.0f, (float)((int)tirer(3) - 1), 0};
      partie.actualiser(DT, c);
      if (partie.etat() == Etat::FINI) break;
      if (k % 300 != 299) continue;
      const float x = partie.tank().x, y = partie.tank().y;
      TEST_ASSERT_TRUE(partie.libre(x, y));
      bool sortie = false;
      for (int o = 0; o < 8 && !sortie; o++) {
        bool passe = true;
        for (int d = 1; d <= 5 && passe; d++) passe = partie.libre(x + d * sinf(o * 0.7854f), y - d * cosf(o * 0.7854f));
        sortie = passe;
      }
      TEST_ASSERT_TRUE_MESSAGE(sortie, "tank coince");
      verifies++;
    }
  }
  TEST_ASSERT_GREATER_THAN(20, verifies);
}

namespace {
RechercheLieu recherche;
Base base;
bool chercher(uint32_t graine) {
  monde.initialiser(graine, false, true);
  if (!placerBase(monde, base)) return false;
  recherche.commencer(monde, base.dx, base.dy, 1);
  return recherche.terminer();
}
// Un tank peut aller du cristal à la base : recherche de proche en proche, tous les PAS px, décor et parcours compris
bool atteignableParPas(const Lieu& l, int PAS) {
  const int N = 2500 / PAS, COTE = 2 * N + 1;
  static Lave lave;
  static Decor decor;
  static std::vector<uint8_t> vu;
  lave.commencer(1, l.x, l.y);
  lave.garder(l.x, l.y, l.parcours);
  lave.actualiser(0, monde, l.x, l.y, 0, 0);
  decor.murs(base.x, base.y, BASE_DEMI_L, BASE_DEMI_H);
  decor.forteresse(&l.parcours);
  decor.commencer(monde, l.x, l.y);
  vu.assign(COTE * COTE, 0);
  using Point = std::pair<float, int>;  // distance à la base, place
  std::priority_queue<Point, std::vector<Point>, std::greater<Point>> file;
  file.push({0, N * COTE + N});
  while (!file.empty()) {
    const int p = file.top().second;
    file.pop();
    const int i = p % COTE - N, j = p / COTE - N;
    if (hypotf(l.x + i * PAS - base.dx, l.y + j * PAS - base.dy) < 10) return true;
    for (int k = 0; k < 4; k++) {
      const int a = i + (k == 0) - (k == 1), b = j + (k == 2) - (k == 3), q = (b + N) * COTE + a + N;
      if (abs(a) >= N || abs(b) >= N || vu[q]) continue;
      vu[q] = 1;
      const float x = l.x + a * PAS, y = l.y + b * PAS;
      if (lave.brule(x, y)) continue;
      decor.suivre(x, y);
      if (decor.libre(x, y, lave, true)) file.push({hypotf(x - base.dx, y - base.dy), q});
    }
  }
  return false;
}
// Une maille de 5 px manque parfois un passage étroit : refait tous les 2 px
bool atteignable(const Lieu& l) { return atteignableParPas(l, 5) || atteignableParPas(l, 2); }
}  // namespace

// Chaque monde a sa base (hors de l'eau, le tank y tient) et son cristal : dans la campagne, assez loin, toujours
// le même, et on peut toujours aller de l'une à l'autre
void test_lieu_du_cristal() {
  float max = 0;
  for (uint32_t g = 1; g <= 200; g++) {
    TEST_ASSERT_TRUE_MESSAGE(chercher(g * 7919), "pas de lieu");
    const Lieu l = recherche.lieu();
    const float distance = hypotf(l.x - base.dx, l.y - base.dy);
    TEST_ASSERT_TRUE(distance >= DISTANCE_MIN);
    TEST_ASSERT_TRUE(monde.region(l.x, l.y) == pixelroad::Region::CAMPAGNE);
    TEST_ASSERT_TRUE(pixelroad::estRoute(monde.sol(l.x, l.y)));
    TEST_ASSERT_TRUE_MESSAGE(atteignable(l), "cristal inaccessible");
    TEST_ASSERT_GREATER_OR_EQUAL(144, l.parcours.longueur);
    for (const auto& ronde : l.parcours.postes)
      for (const Point& p : ronde) {
        TEST_ASSERT_FALSE(l.parcours.mur(Lave::caseDe(p.x), Lave::caseDe(p.y)));
        TEST_ASSERT_TRUE(hypotf(p.x - l.x, p.y - l.y) < 180);
      }
    max = fmaxf(max, distance);
    if (g > 5) continue;
    TEST_ASSERT_TRUE(chercher(g * 7919));
    TEST_ASSERT_EQUAL_FLOAT(l.x, recherche.lieu().x);
    TEST_ASSERT_EQUAL_FLOAT(l.y, recherche.lieu().y);
  }
  printf("  cristal a %.0f px au plus\n", max);
}

// Du cristal à l'extérieur de la forteresse, tous les 2 px, sans toucher de case brûlante
bool sortieOuverte(const Lieu& l, const Lave& lave, Decor& decor) {
  constexpr int N = 90, COTE = 2 * N + 1;
  static std::vector<uint8_t> vu;
  vu.assign(COTE * COTE, 0);
  std::vector<int> file{N * COTE + N};
  for (size_t n = 0; n < file.size(); n++) {
    const int i = file[n] % COTE - N, j = file[n] / COTE - N;
    if (!l.parcours.enceinteEn(l.x + i * 2, l.y + j * 2)) return true;
    for (int k = 0; k < 4; k++) {
      const int a = i + (k == 0) - (k == 1), b = j + (k == 2) - (k == 3), q = (b + N) * COTE + a + N;
      if (abs(a) > N || abs(b) > N || vu[q]) continue;
      vu[q] = 1;
      const float x = l.x + a * 2, y = l.y + b * 2;
      decor.suivre(x, y);
      if (!lave.brule(x, y) && decor.libre(x, y, lave, true)) file.push_back(q);
    }
  }
  return false;
}

// Les deux tours : 3 obus chacune, elles tirent sur le joueur devant le pont ; détruites, le pont s'abaisse. Un retour à la
// base les relève
void test_tours() {
  TEST_ASSERT_TRUE(chercher(7919));
  const Lieu l = recherche.lieu();
  const Parcours& p = l.parcours;
  Base loin;
  loin.x = loin.y = loin.dx = loin.dy = -1e5f;
  partie.commencer(monde, 1, l, loin);
  TEST_ASSERT_TRUE(partie.pontLeve());
  TEST_ASSERT_EQUAL(2, partie.combat().nbTours());
  const float mx = (p.tours[0].x + p.tours[1].x) / 2, my = (p.tours[0].y + p.tours[1].y) / 2;
  const float d = hypotf(mx - l.x, my - l.y), ux = (mx - l.x) / d, uy = (my - l.y) / d;
  bool baisse = false, tire = false;
  // Sans l'attaquer : elle finit par tirer
  for (int k = 0; k < 1000 && !tire; k++) {
    partie.placer(p.tours[0].x + ux * 34, p.tours[0].y + uy * 34, atan2f(-ux, uy));
    Commande c;
    c.gaz = 0.11f;
    partie.actualiser(DT, c);
    tire = partie.combat().evenements() & EVT_TIR_ENNEMI;
  }
  TEST_ASSERT_TRUE_MESSAGE(tire, "la tour ne tire pas");
  for (int t = 0; t < 2; t++) {
    int coups = 0;
    for (int k = 0; k < 3000 && partie.combat().nbTours() == 2 - t; k++) {
      const float x = p.tours[t].x + ux * 34, y = p.tours[t].y + uy * 34;
      partie.placer(x, y, atan2f(-ux, uy));
      Commande c;
      c.gaz = 0.11f;
      partie.actualiser(DT, c);
      coups += partie.tirer();
      baisse |= partie.evenements() & EVT_PONT;
      if (partie.etat() == Etat::FINI) partie.repartir(), t = 0, coups = 0;
    }
    TEST_ASSERT_EQUAL(1 - t, partie.combat().nbTours());
    TEST_ASSERT_LESS_OR_EQUAL(5, coups);
  }
  TEST_ASSERT_TRUE(baisse);
  TEST_ASSERT_FALSE(partie.pontLeve());
  partie.repartir();
  TEST_ASSERT_TRUE(partie.pontLeve());
  TEST_ASSERT_EQUAL(2, partie.combat().nbTours());
}

// Cristal pris : des tanks sortent des bâtiments, plus nombreux quand on a déjà gagné des cristaux ; aucun si le joueur
// est déjà dehors
void test_renforts() {
  TEST_ASSERT_TRUE(chercher(7919));
  static Lieu l;
  l = recherche.lieu();
  Base loin;
  loin.x = loin.y = loin.dx = loin.dy = -1e5f;
  const uint8_t GAGNES[] = {0, 0x06, 0x1E};  // pas la campagne, celle de ce cristal
  for (int n = 0; n < 3; n++)
    for (bool dehors : {false, true}) {
      partie.commencer(monde, 1 + n, &l, 1, GAGNES[n], loin);
      partie.combatModifiable().retirerGardiens();
      partie.placer(l.x, l.y, 0);
      Commande c;
      c.gaz = 0.11f;
      int sortis = 0, plus = 0;
      for (int k = 0; k < 500; k++) {
        const float loinPx = dehors && partie.cristalPorte() ? 150 : 0;
        partie.placer(l.x + loinPx, l.y, 0);
        partie.actualiser(DT, c);
        sortis += (partie.evenements() & EVT_RENFORT) != 0;
        plus = partie.combat().nbGardiens() > plus ? partie.combat().nbGardiens() : plus;
        if (partie.etat() == Etat::FINI) break;
      }
      TEST_ASSERT_EQUAL(dehors ? 0 : n + 1, sortis);
      if (!dehors) TEST_ASSERT_GREATER_THAN(0, plus);
    }
}

// La forteresse, dans les quatre sens : la pierre arrête tank et obus, l'eau et le décor n'y comptent plus, et la lave
// réveillée ne monte jamais sur la pierre ni sur le pont (la sortie reste ouverte)
void test_forteresse() {
  static Lave lave;
  static Decor decor;
  uint16_t quarts = 0;  // un bit par plan et par sens
  for (uint32_t g = 1; g <= 120 && quarts != 0xFFF; g++) {
    TEST_ASSERT_TRUE(chercher(g * 7919));
    const Lieu l = recherche.lieu();
    const Parcours& p = l.parcours;
    TEST_ASSERT_TRUE(p.forteresse);
    // Jamais d'eau devant le pont : chaque case du pont prolongée de 48 px vers l'extérieur
    for (int32_t j = p.j0; j < p.j0 + PARCOURS_N; j++)
      for (int32_t i = p.i0; i < p.i0 + PARCOURS_N; i++) {
        if (!p.pontCase(i, j)) continue;
        const int ux = p.quart == 1 ? -1 : p.quart == 3 ? 1 : 0, uy = p.quart == 0 ? 1 : p.quart == 2 ? -1 : 0;
        for (int d = 0; d <= 48; d += 2) {
          const float x = i * 8 + 4 + ux * d, y = j * 8 + 4 + uy * d;
          if (!p.enceinteEn(x, y)) TEST_ASSERT_TRUE_MESSAGE(monde.sol(x, y) != pixelroad::Sol::EAU, "eau devant le pont");
        }
      }
    const int sens = p.plan * 4 + p.quart;
    if (quarts >> sens & 1) continue;
    quarts |= 1 << sens;
    lave.commencer(g, l.x, l.y);
    lave.garder(l.x, l.y, p);
    decor.murs(0, 0, 0, 0);
    decor.forteresse(&p);
    decor.commencer(monde, l.x, l.y);
    lave.eveiller();
    int ponts = 0, pierres = 0;
    for (int k = 0; k < 1500; k++) lave.actualiser(DT, monde, l.x, l.y, 0, 0);
    TEST_ASSERT_GREATER_THAN(300, lave.nbBrulantes());
    for (int32_t j = p.j0 + 1; j < p.j0 + PARCOURS_N - 1; j++)
      for (int32_t i = p.i0 + 1; i < p.i0 + PARCOURS_N - 1; i++) {
        const float x = i * 8 + 4, y = j * 8 + 4;
        const bool pierre = p.pierreCase(i, j);
        decor.suivre(x, y);
        // Sur la première case, un objet du dehors peut déborder
        const bool bord = i == p.i0 + 1 || j == p.j0 + 1 || i == p.i0 + PARCOURS_N - 2 || j == p.j0 + PARCOURS_N - 2;
        if (pierre || !bord) TEST_ASSERT_EQUAL(pierre, decor.arreteObus(x, y, lave));
        if (pierre) TEST_ASSERT_FALSE(decor.libre(x, y, lave));
        if (pierre || p.caseDans(p.couloir, i, j)) TEST_ASSERT_LESS_THAN(Lave::ANNONCEE, lave.etat(i, j));
        pierres += pierre;
        ponts += p.pontCase(i, j);
      }
    TEST_ASSERT_EQUAL(10, ponts);
    for (const auto& ronde : p.postes)  // les gardiens et les renforts ont la place
      for (const Point& q : ronde) TEST_ASSERT_FALSE(p.touchePierre(q.x, q.y, RAYON_TANK));
    for (const Point& q : p.sorties) TEST_ASSERT_FALSE(p.touchePierre(q.x, q.y, RAYON_TANK));
    TEST_ASSERT_TRUE_MESSAGE(atteignable(l), "enferme");
    // La lave réveillée depuis 30 s : on va encore du cristal à la porte
    TEST_ASSERT_TRUE_MESSAGE(sortieOuverte(l, lave, decor), "sortie fermee par la lave");
    decor.forteresse(&p, true);
    decor.commencer(monde, l.x, l.y);
    TEST_ASSERT_FALSE_MESSAGE(sortieOuverte(l, lave, decor), "pont leve : porte ouverte");
    TEST_ASSERT_GREATER_THAN(150, pierres);
  }
  decor.forteresse(nullptr);
  TEST_ASSERT_EQUAL_HEX16(0xFFF, quarts);
}

// Ponts d'AVENTURE : 18 px de large sur l'eau (un peu moins dans les virages, 14 au moins) ; ZoneSol (tuiles) et sol() (collisions) d'accord
void test_ponts_larges() {
  static pixelroad::ZoneSol zone;
  static uint8_t lu[64 * 64];
  int points = 0, ponts = 0;
  for (uint32_t g = 1; g <= 4; g++) {
    monde.initialiser(g * 7919, false, true);
    for (int32_t j = -12; j <= 12; j++)
      for (int32_t i = -12; i <= 12; i++)
        for (auto axe : {pixelroad::HORIZONTALE, pixelroad::VERTICALE}) {
          pixelroad::Route r;
          if (!monde.route(i, j, axe, r)) continue;
          bool pont = false;
          for (int n = 1; n < 32; n++) {
            float x, y, ax, ay, bx, by;
            pixelroad::Monde::point(r, n / 32.0f, x, y);
            if (monde.sol(x, y) != pixelroad::Sol::PONT) continue;
            pixelroad::Monde::point(r, (n - 1) / 32.0f, ax, ay);
            pixelroad::Monde::point(r, (n + 1) / 32.0f, bx, by);
            const float d = hypotf(bx - ax, by - ay), ux = (bx - ax) / d, uy = (by - ay) / d;
            for (float s = -7; s <= 7; s += 1)
              TEST_ASSERT_TRUE_MESSAGE(monde.sol(x - uy * s, y + ux * s) != pixelroad::Sol::EAU, "pont etroit");
            points++;
            pont = true;
          }
          if (!pont || ++ponts % 40) continue;
          zone.preparer(monde, i * 64.0f, j * 64.0f, 64, 64);
          zone.lignes(0, 64, lu);
          for (int k = 0; k < 64 * 64; k++)
            TEST_ASSERT_EQUAL((int)monde.sol(i * 64.0f + k % 64, j * 64.0f + k / 64), lu[k]);
        }
  }
  TEST_ASSERT_GREATER_THAN(500, points);
}

// Les murs du parcours : oubliés de loin, remis à l'identique en approchant
void test_murs() {
  static Lave lave;
  TEST_ASSERT_TRUE(chercher(7919));
  const Lieu l = recherche.lieu();
  lave.commencer(1, l.x - 500, l.y);
  lave.garder(l.x, l.y, l.parcours);
  lave.actualiser(DT, monde, l.x - 500, l.y, 0, 0);
  TEST_ASSERT_EQUAL(0, lave.nbBrulantes());
  for (float dx = 500; dx >= 100; dx -= 1) lave.actualiser(DT, monde, l.x - dx, l.y, 0, 0);
  const int n = lave.nbBrulantes();
  TEST_ASSERT_GREATER_THAN(80, n);
  TEST_ASSERT_FALSE(lave.brule(l.x, l.y));
  for (float dx = 100; dx <= 500; dx += 1) lave.actualiser(DT, monde, l.x - dx, l.y, 0, 0);
  TEST_ASSERT_EQUAL(0, lave.nbBrulantes());
  for (float dx = 500; dx >= 0; dx -= 1) lave.actualiser(DT, monde, l.x - dx, l.y, 0, 0);
  TEST_ASSERT_EQUAL(n, lave.nbBrulantes());
}

// Pris puis mort dans la lave : retour à la base, cristal remis à sa place. Sorti de la zone puis mort : il est tombé
// là. La lave reste réveillée jusqu'au bout. Ramassé et déposé à la base : gagné
void test_mission() {
  TEST_ASSERT_TRUE(chercher(7919));
  const Lieu l = recherche.lieu();
  Commande c;
  c.volant = 0.2f;
  partie.commencer(monde, 1, l, base);
  TEST_ASSERT_TRUE(partie.libre(base.dx, base.dy));
  TEST_ASSERT_FALSE(partie.libre(base.x, base.y));  // murs pleins
  partie.actualiser(DT, c);
  auto prendre = [&](float x, float y) {
    partie.placer(x, y, 0);
    partie.actualiser(DT, c);
    TEST_ASSERT_TRUE(partie.evenements() & EVT_CRISTAL_PRIS);
    TEST_ASSERT_TRUE(partie.cristalPorte());
  };
  auto mourir = [&] {
    const int32_t i = Lave::caseDe(partie.tank().x), j = Lave::caseDe(partie.tank().y);
    for (int k = 0; k < 2000 && enCours(); k++) {
      partie.laveModifiable().poser(i, j, Lave::BRULANTE);
      partie.actualiser(DT, c);
    }
    TEST_ASSERT_TRUE(partie.etat() == Etat::FINI);
    partie.repartir();
    TEST_ASSERT_TRUE(partie.etat() == Etat::ATTENTE);
    TEST_ASSERT_EQUAL(VIES, partie.vies());
    TEST_ASSERT_EQUAL_FLOAT(base.dx, partie.tank().x);
    TEST_ASSERT_EQUAL_FLOAT(base.dy, partie.tank().y);
    partie.actualiser(DT, c);
  };
  prendre(l.x, l.y);
  mourir();
  TEST_ASSERT_EQUAL(1, partie.retours());
  TEST_ASSERT_TRUE(partie.etatCristal() == EtatCristal::EN_PLACE);
  TEST_ASSERT_EQUAL_FLOAT(l.x, partie.cristal().x);

  prendre(l.x, l.y);
  const float sx = l.x + RAYON_ZONE + 2, sy = l.y;
  partie.placer(sx, sy, 0);
  partie.actualiser(DT, c);
  TEST_ASSERT_TRUE(partie.evenements() & EVT_SORTI);
  TEST_ASSERT_TRUE(partie.etat() == Etat::COURSE);  // pas encore gagné
  TEST_ASSERT_FALSE(partie.enFuite());
  TEST_ASSERT_TRUE(partie.lave().mode() == ModeLave::EVEILLEE);
  partie.placer(l.x + 150, l.y, 0);  // il y retourne : la lave revient, et on ne ressort qu'une fois
  partie.actualiser(DT, c);
  TEST_ASSERT_TRUE(partie.enFuite());
  partie.placer(sx, sy, 0);
  partie.actualiser(DT, c);
  TEST_ASSERT_FALSE(partie.evenements() & EVT_SORTI);
  mourir();
  TEST_ASSERT_TRUE(partie.etatCristal() == EtatCristal::TOMBE);
  TEST_ASSERT_FLOAT_WITHIN(1, sx, partie.cristal().x);

  prendre(partie.cristal().x, partie.cristal().y);
  TEST_ASSERT_TRUE(partie.lave().mode() == ModeLave::EVEILLEE);
  partie.tirer();
  partie.placer(base.dx, base.dy, 0);
  partie.actualiser(DT, c);
  TEST_ASSERT_TRUE(partie.evenements() & EVT_CRISTAL_GAGNE);
  TEST_ASSERT_TRUE(partie.evenements() & EVT_RECHARGE);
  TEST_ASSERT_EQUAL(OBUS_MAX, partie.combat().obus());
  TEST_ASSERT_TRUE(partie.etat() == Etat::GAGNEE);
  TEST_ASSERT_TRUE(partie.etatCristal() == EtatCristal::DEPOSE);
  for (int k = 0; k < 2000 && partie.lave().mode() != ModeLave::CALME; k++) partie.actualiser(DT, {});
  TEST_ASSERT_TRUE(partie.lave().mode() == ModeLave::CALME);
}

// Gardiens : présents dès le départ, dans leur coin tant que le joueur est loin, jamais dans la lave ; ils attaquent
// quand il approche ; détruits, ils ne reviennent qu'après un retour à la base. Aucun autre ennemi dans la zone
void test_gardiens() {
  Commande c;
  c.volant = 0.2f;
  int touches = 0;
  for (int g = 1; g <= 12; g++) {
    TEST_ASSERT_TRUE(chercher(g * 7919));
    const Lieu l = recherche.lieu();
    partie.commencer(monde, g, l, base, MAX_GARDIENS);
    TEST_ASSERT_EQUAL(MAX_GARDIENS, partie.combat().nbGardiens());
    // Assez près pour qu'ils bougent, pas assez pour être vu
    partie.placer(l.x + 105 + 80, l.y, 0);
    for (int k = 0; k < 1000 && enCours(); k++) {
      partie.actualiser(DT, c);
      TEST_ASSERT_EQUAL(0, partie.combat().nbEnnemis() - partie.combat().nbGardiens());
      for (int e = 0; e < MAX_ENNEMIS; e++) {
        const Ennemi& n = partie.combat().ennemi(e);
        if (!n.actif) continue;
        TEST_ASSERT_TRUE(n.gardien);
        TEST_ASSERT_FALSE(partie.lave().brule(n.tank.x, n.tank.y));
        TEST_ASSERT_TRUE(hypotf(n.tank.x - (n.rx[0] + n.rx[1]) / 2, n.tank.y - (n.ry[0] + n.ry[1]) / 2) < 110);
      }
    }
    TEST_ASSERT_EQUAL(MAX_GARDIENS, partie.combat().nbGardiens());
    const Point p = l.parcours.postes[1][0];  // au milieu d'eux : ils tirent
    partie.placer(p.x, p.y, 0);
    for (int k = 0; k < 1500 && enCours(); k++) partie.actualiser(DT, c);
    touches += VIES - partie.vies();
    partie.repartir();
    TEST_ASSERT_EQUAL(MAX_GARDIENS, partie.combat().nbGardiens());
  }
  TEST_ASSERT_GREATER_THAN(20, touches);
}

// Six cristaux : un par région, assez éloignés les uns des autres, atteignables ; même graine = mêmes lieux. Quelques
// mondes n'ont pas les six à portée : le jeu en tire un autre
void test_six_cristaux() {
  static RechercheLieu autre;
  int incomplets = 0;
  for (uint32_t g = 1; g <= 60; g++) {
    monde.initialiser(g * 7919, false, true);
    placerBase(monde, base);
    recherche.commencer(monde, base.dx, base.dy);
    if (!recherche.terminer()) {
      incomplets++;
      continue;
    }
    for (int k = 0; k < NB_CRISTAUX; k++) {
      const Lieu& l = recherche.lieux()[k];
      TEST_ASSERT_EQUAL(k, (int)l.region);
      TEST_ASSERT_TRUE(monde.region(l.x, l.y) == l.region);
      TEST_ASSERT_TRUE(hypotf(l.x - base.dx, l.y - base.dy) >= DISTANCE_MIN);
      for (int m = 0; m < k; m++)
        TEST_ASSERT_TRUE(hypotf(l.x - recherche.lieux()[m].x, l.y - recherche.lieux()[m].y) >= ENTRE_CRISTAUX);
    }
    if (g > 5) continue;
    autre.commencer(monde, base.dx, base.dy);
    TEST_ASSERT_TRUE(autre.terminer());
    for (int k = 0; k < NB_CRISTAUX; k++) {
      TEST_ASSERT_EQUAL_FLOAT(recherche.lieux()[k].x, autre.lieux()[k].x);
      TEST_ASSERT_EQUAL_MEMORY(recherche.lieux()[k].parcours.murs, autre.lieux()[k].parcours.murs, sizeof(Parcours::murs));
    }
  }
  printf("  %d mondes incomplets sur 60\n", incomplets);
  TEST_ASSERT_LESS_THAN(20, incomplets);
}

// Toute l'aventure : le plus proche d'abord, chaque cristal ramené améliore le tank et ne revient pas
void test_aventure_complete() {
  for (uint32_t g = 1;; g++) {
    TEST_ASSERT_LESS_THAN(20, g);
    monde.initialiser(g * 7919, false, true);
    placerBase(monde, base);
    recherche.commencer(monde, base.dx, base.dy);
    if (recherche.terminer()) break;
  }
  Commande c;
  c.volant = 0.2f;
  partie.commencer(monde, 3, recherche.lieux(), NB_CRISTAUX, 0, base);
  partie.actualiser(DT, c);
  for (int n = 0; n < NB_CRISTAUX; n++) {
    TEST_ASSERT_EQUAL(n, nbCristaux(partie.gagnes()));
    const Lieu l = partie.cristal();
    float min = 1e9f;
    for (int k = 0; k < NB_CRISTAUX; k++)
      if (partie.enPlace(k)) min = fminf(min, hypotf(partie.lieu(k).x - base.dx, partie.lieu(k).y - base.dy));
    TEST_ASSERT_FLOAT_WITHIN(1, min, hypotf(l.x - base.dx, l.y - base.dy));
    TEST_ASSERT_EQUAL(gardiensPour(partie.gagnes()), partie.combat().nbGardiens());
    partie.placer(l.x, l.y, 0);
    partie.actualiser(DT, c);
    TEST_ASSERT_TRUE(partie.cristalPorte());
    partie.placer(base.dx, base.dy, 0);  // sorti, puis déposé à l'image suivante
    for (int k = 0; k < 2 && partie.etat() == Etat::COURSE; k++) partie.actualiser(DT, c);
    TEST_ASSERT_TRUE(partie.etat() == Etat::GAGNEE);
    TEST_ASSERT_TRUE(partie.gagnes() >> (int)l.region & 1);
    TEST_ASSERT_EQUAL(ameliorations(partie.gagnes()).limites.vies, partie.vies());
    TEST_ASSERT_EQUAL(ameliorations(partie.gagnes()).limites.obus, partie.combat().obus());
    partie.continuer();
    partie.actualiser(DT, c);
    TEST_ASSERT_TRUE(partie.etat() == Etat::COURSE);
  }
  TEST_ASSERT_EQUAL(TOUS_LES_CRISTAUX, partie.gagnes());
  TEST_ASSERT_EQUAL(6, partie.vies());
  for (int k = 0; k < 500; k++) partie.actualiser(DT, c);  // plus rien à chercher : ni lave ni gardien
  TEST_ASSERT_EQUAL(0, partie.lave().nbBrulantes());
  TEST_ASSERT_EQUAL(0, partie.combat().nbGardiens());
}

// Un gardien détruit ne revient pas quand on passe d'un lieu à l'autre, seulement après une défaite. Avec un cristal,
// on n'en prend pas un deuxième
void test_changement_de_lieu() {
  Commande c;
  c.volant = 0.2f;
  partie.commencer(monde, 3, recherche.lieux(), NB_CRISTAUX, 0, base);  // le monde du test précédent
  partie.actualiser(DT, c);
  const Lieu a = partie.cristal();
  const Lieu& b = partie.lieu(((int)a.region + 1) % NB_CRISTAUX);
  auto aller = [&](const Lieu& l, float dx) {
    partie.placer(l.x + dx, l.y, 0);
    partie.actualiser(DT, c);
  };
  TEST_ASSERT_EQUAL(2, partie.combat().nbGardiens());
  for (int k = 0; k < MAX_ENNEMIS && partie.combat().nbGardiens() == 2; k++) {
    const Ennemi e = partie.combat().ennemi(k);
    if (!e.actif) continue;
    for (int n = 0; n < 400 && partie.combat().nbGardiens() == 2; n++) {
      const Ennemi& m = partie.combat().ennemi(k);
      partie.laveModifiable().poser(Lave::caseDe(m.tank.x), Lave::caseDe(m.tank.y), Lave::BRULANTE);
      partie.placer(m.tank.x + 100, m.tank.y, 0);
      partie.actualiser(DT, c);
    }
  }
  TEST_ASSERT_EQUAL(1, partie.combat().nbGardiens());
  aller(b, 150);
  TEST_ASSERT_TRUE(partie.cristal().region == b.region);
  TEST_ASSERT_EQUAL(2, partie.combat().nbGardiens());
  aller(a, 150);
  TEST_ASSERT_EQUAL(1, partie.combat().nbGardiens());
  aller(a, 0);
  TEST_ASSERT_TRUE(partie.cristalPorte());
  aller(b, 0);
  aller(b, 0);
  TEST_ASSERT_TRUE(partie.cristalPorte());
  TEST_ASSERT_TRUE(partie.cristal().region == a.region);
  TEST_ASSERT_TRUE(partie.enPlace((int)b.region));
  partie.repartir();  // tombé près de b
  TEST_ASSERT_TRUE(partie.etatCristal() == EtatCristal::TOMBE);
  TEST_ASSERT_TRUE(partie.cristal().region == a.region);
}

void test_ameliorations() {
  TEST_ASSERT_EQUAL(VIES, ameliorations(0).limites.vies);
  const Ameliorations a = ameliorations(TOUS_LES_CRISTAUX);
  TEST_ASSERT_EQUAL(VIES + 1, a.limites.vies);
  TEST_ASSERT_EQUAL(OBUS_MAX_AMELIORE, a.limites.obus);
  TEST_ASSERT_EQUAL(MINES_MAX_AMELIORE, a.limites.mines);
  TEST_ASSERT_TRUE(a.limites.retourObus < RETOUR_OBUS_S && a.brulure > 1 && a.vitesse > 1);
  TEST_ASSERT_EQUAL(2, gardiensPour(0));
  TEST_ASSERT_EQUAL(6, gardiensPour(0x1F));
  Sauvegarde s;
  TEST_ASSERT_FALSE(s.aContinuer());
  s.cristaux = 5;
  TEST_ASSERT_TRUE(s.aContinuer());
  s.finie = 1;
  TEST_ASSERT_FALSE(s.aContinuer());
}

namespace {
// Un endroit sans obstacle ni route sur 60 px, au milieu d'une région
bool placeDans(pixelroad::Region region, float& x, float& y, int marge = 40) {
  static Lave vide;
  static Decor decor;
  for (uint32_t g = 1; g < 30; g++) {
    monde.initialiser(g * 7919, false, true);
    for (int k = 0; k < 3000; k++) {
      x = (k % 60 - 30) * 40;
      y = (k / 60 - 25) * 40;
      if (monde.region(x, y) != region) continue;
      decor.commencer(monde, x, y);
      vide.commencer(1, x, y);
      bool bon = true;
      for (int d = -marge; d <= marge && bon; d += 5)
        for (int e = -marge; e <= marge && bon; e += 5) {
          decor.suivre(x + d, y + e);
          bon = monde.region(x + d, y + e) == region && !pixelroad::estRoute(monde.sol(x + d, y + e)) &&
                decor.libre(x + d, y + e, vide, true);
        }
      if (bon) return true;
    }
  }
  return false;
}
}  // namespace

// Neige : lancé vers le haut puis tourné à droite, le tank glisse encore vers le haut ; ailleurs, non
void test_neige_glisse() {
  float derive[2];
  const pixelroad::Region regions[2] = {pixelroad::Region::NEIGE, pixelroad::Region::DESERT};
  for (int n = 0; n < 2; n++) {
    float x, y;
    TEST_ASSERT_TRUE(placeDans(regions[n], x, y));
    debuter(1);
    partie.placer(x, y + 35, 0);
    Commande c;
    c.gaz = 1;
    for (int k = 0; k < 40; k++) partie.actualiser(DT, c);
    TEST_ASSERT_TRUE(partie.region() == regions[n]);
    c.volant = 1;
    while (partie.tank().angle < 1.5f) partie.actualiser(DT, c);
    derive[n] = -partie.tank().vy;
    c = {};
    for (int k = 0; k < 150; k++) partie.actualiser(DT, c);
    TEST_ASSERT_TRUE(hypotf(partie.tank().vx, partie.tank().vy) < 1);  // il finit par s'arrêter
  }
  TEST_ASSERT_GREATER_THAN(8, derive[0]);
  TEST_ASSERT_LESS_THAN(6, derive[1]);
}

// Désert : des jets annoncés, jamais tout près du tank, qui s'éteignent ; rien ailleurs
void test_desert_jaillit() {
  static Lave lave, avant;
  float x, y;
  TEST_ASSERT_TRUE(placeDans(pixelroad::Region::DESERT, x, y));
  lave.commencer(1, x, y);
  int allumees = 0, max = 0;
  for (int k = 0; k < 3000; k++) {
    avant = lave;
    lave.actualiser(DT, monde, x, y, 0, 0);
    lave.jaillir(DT, monde, x, y, 0, 0);
    const int32_t ci = Lave::caseDe(x), cj = Lave::caseDe(y);
    for (int32_t j = cj - 14; j <= cj + 14; j++)
      for (int32_t i = ci - 14; i <= ci + 14; i++) {
        if (lave.etat(i, j) < Lave::ANNONCEE) continue;
        TEST_ASSERT_TRUE(hypotf((i + 0.5f) * 8 - x, (j + 0.5f) * 8 - y) > 16);
        if (lave.etat(i, j) == Lave::BRULANTE && avant.etat(i, j) != Lave::BRULANTE) {
          TEST_ASSERT_EQUAL(Lave::ANNONCEE, avant.etat(i, j));
          allumees++;
        }
      }
    if (lave.nbBrulantes() > max) max = lave.nbBrulantes();
  }
  TEST_ASSERT_GREATER_THAN(50, allumees);
  TEST_ASSERT_LESS_OR_EQUAL(25, max);
  for (int k = 0; k < 300; k++) lave.actualiser(DT, monde, x, y, 0, 0);
  TEST_ASSERT_EQUAL(0, lave.nbBrulantes());
  TEST_ASSERT_TRUE(placeDans(pixelroad::Region::NEIGE, x, y));
  lave.commencer(1, x, y);
  for (int k = 0; k < 1000; k++) {
    lave.actualiser(DT, monde, x, y, 0, 0);
    lave.jaillir(DT, monde, x, y, 0, 0);
  }
  TEST_ASSERT_EQUAL(0, lave.nbBrulantes());
}

// Grandes régions : les six à portée, peu de frontières
void test_grandes_regions() {
  int changements = 0, points = 0;
  for (uint32_t g = 1; g <= 20; g++) {
    monde.initialiser(g * 7919, false, true);
    uint8_t vues = 0;
    for (int j = -40; j <= 40; j++)
      for (int i = -40; i <= 40; i++) {
        const pixelroad::Region r = monde.region(i * 40, j * 40);
        vues |= 1 << (int)r;
        points++;
        changements += monde.region(i * 40 + 40, j * 40) != r;
      }
    TEST_ASSERT_EQUAL_HEX8(TOUS_LES_CRISTAUX, vues);
  }
  TEST_ASSERT_LESS_THAN(points / 10, changements);  // une frontière tous les 400 px au moins, en moyenne
}

namespace {
Postes postes;
bool placerPostes(uint32_t graine) {
  static RechercheLieu six;
  monde.initialiser(graine, false, true);
  placerBase(monde, base);
  six.commencer(monde, base.dx, base.dy);
  if (!six.terminer()) return false;
  postes.commencer(monde, base.dx, base.dy, six.lieux(), NB_CRISTAUX);
  while (postes.avancer()) {
  }
  for (int k = 0; k < postes.nb(); k++)
    for (int l = 0; l < NB_CRISTAUX; l++)
      TEST_ASSERT_TRUE(hypotf(postes.poste(k).x - six.lieux()[l].x, postes.poste(k).y - six.lieux()[l].y) > 270);
  return true;
}
// Partie devant le poste k, le tank à d px de la barrière sur la route
const Poste& devant(int k, float d) {
  debuter(1);
  partie.surveiller(&postes);
  const Poste& p = postes.poste(k);
  p.horizontale ? partie.placer(p.x - d, p.y, 1.5707963f) : partie.placer(p.x, p.y + d, 0);
  return p;
}
int sentinelles(bool fixe) {
  int n = 0;
  for (int k = 0; k < MAX_ENNEMIS; k++) {
    const Ennemi& e = partie.combat().ennemi(k);
    n += e.actif && e.sentinelle && e.fixe == fixe;
  }
  return n;
}
}  // namespace

// Sur une grande route, à une frontière, espacés, loin de la base ; il y en a toujours
void test_postes_places() {
  int faits = 0;
  for (uint32_t g = 1; g <= 12; g++) {
    if (!placerPostes(g * 7919)) continue;
    faits++;
    TEST_ASSERT_GREATER_THAN(3, postes.nb());
    for (int k = 0; k < postes.nb(); k++) {
      const Poste& p = postes.poste(k);
      TEST_ASSERT_TRUE(monde.sol(p.x, p.y) == Sol::GRANDE_ROUTE);
      TEST_ASSERT_TRUE(hypotf(p.x - base.dx, p.y - base.dy) > 170);
      for (int l = 0; l < k; l++) TEST_ASSERT_TRUE(hypotf(p.x - postes.poste(l).x, p.y - postes.poste(l).y) > ENTRE_POSTES);
    }
  }
  TEST_ASSERT_GREATER_THAN(9, faits);
}

// Fermé : la barrière arrête le tank, la sentinelle ne bouge pas et tire
void test_poste_ferme() {
  TEST_ASSERT_TRUE(placerPostes(7919));
  const Poste& p = devant(0, 45);
  Commande c;
  c.volant = 0.2f;
  partie.actualiser(DT, c);
  partie.placer(partie.tank().x, partie.tank().y, p.horizontale ? 1.5707963f : 0);
  c.volant = 0;
  c.gaz = 1;
  bool tir = false;
  for (int k = 0; k < 400 && partie.etat() == Etat::COURSE; k++) {
    partie.actualiser(DT, c);
    tir |= (partie.combat().evenements() & EVT_TIR_ENNEMI) != 0;
    TEST_ASSERT_TRUE(p.memeCote(p.x - 1, p.y + 1, partie.tank().x, partie.tank().y));
    TEST_ASSERT_EQUAL(1, sentinelles(true));
    for (int e = 0; e < MAX_ENNEMIS; e++)
      if (partie.combat().ennemi(e).actif && partie.combat().ennemi(e).fixe) {
        TEST_ASSERT_EQUAL_FLOAT(p.tx, partie.combat().ennemi(e).tank.x);
        TEST_ASSERT_EQUAL_FLOAT(p.ty, partie.combat().ennemi(e).tank.y);
      }
  }
  TEST_ASSERT_TRUE(tir);
  TEST_ASSERT_FALSE(p.ouvert);
}

// Deux obus sur la barrière : elle s'ouvre, et la sentinelle quitte son poste pour poursuivre le joueur
void test_barriere_detruite() {
  TEST_ASSERT_TRUE(placerPostes(7919));
  const Poste& p = devant(0, 40);
  Commande c;
  c.gaz = 0.15f;
  int ouvertures = 0;
  for (int k = 0; k < 250; k++) {
    if (k && !p.ouvert) partie.tirer();
    partie.actualiser(DT, k ? Commande() : c);
    ouvertures += (partie.evenements() & EVT_POSTE) != 0;
    if (p.ouvert) break;
  }
  TEST_ASSERT_EQUAL(1, ouvertures);
  TEST_ASSERT_EQUAL(0, sentinelles(true));
  TEST_ASSERT_EQUAL(1, sentinelles(false));
  TEST_ASSERT_TRUE(partie.libre(p.x, p.y));
  float loin = 0;
  // Le joueur s'éloigne sur la route
  p.horizontale ? partie.placer(p.x - 90, partie.tank().y, 1.5707963f) : partie.placer(partie.tank().x, p.y + 90, 0);
  for (int k = 0; k < 250; k++) {
    partie.actualiser(DT, {});
    for (int e = 0; e < MAX_ENNEMIS; e++) {
      const Ennemi& t = partie.combat().ennemi(e);
      if (t.actif && t.sentinelle) loin = fmaxf(loin, hypotf(t.tank.x - p.tx, t.tank.y - p.ty));
    }
  }
  TEST_ASSERT_GREATER_THAN(5, loin);  // elle a bougé
}

// Sentinelle détruite : la barrière s'ouvre et le reste, même en revenant ; loin d'un poste fermé, il se referme entier
void test_sentinelle_detruite() {
  TEST_ASSERT_TRUE(placerPostes(7919));
  const Poste& p = devant(0, 60);
  Commande c;
  c.gaz = 0.15f;
  partie.actualiser(DT, c);
  partie.actualiser(DT, {});
  TEST_ASSERT_EQUAL(1, sentinelles(true));
  TEST_ASSERT_FALSE(partie.libre(p.x, p.y));
  const float x = partie.tank().x, y = partie.tank().y;
  partie.placer(x + 1000, y, 0);
  partie.actualiser(DT, {});
  TEST_ASSERT_EQUAL(0, sentinelles(true));
  TEST_ASSERT_FALSE(p.ouvert);
  partie.placer(x, y, 0);
  partie.actualiser(DT, {});
  TEST_ASSERT_EQUAL(1, sentinelles(true));
  for (int k = 0; k < 500 && !p.ouvert; k++) {
    // Tire de près, de la route, tourné vers elle
    const float tx = p.x - (p.horizontale ? 20 : 0), ty = p.y + (p.horizontale ? 0 : 20);
    partie.placer(tx, ty, atan2f(p.tx - tx, ty - p.ty));
    partie.tirer();
    partie.actualiser(DT, {});
  }
  TEST_ASSERT_TRUE(p.ouvert);
  TEST_ASSERT_EQUAL(0, sentinelles(true) + sentinelles(false));
  TEST_ASSERT_TRUE(partie.libre(p.x, p.y));
  partie.placer(x + 1000, y, 0);
  partie.actualiser(DT, {});
  partie.placer(x, y, 0);
  partie.actualiser(DT, {});
  TEST_ASSERT_EQUAL(0, sentinelles(true));
}

// Forêt : trois tanks d'un coup, puis un long répit. Ailleurs, un seul
void test_embuscade() {
  const struct {
    pixelroad::Region region;
    int embuscades, ennemis;
  } CAS[] = {{pixelroad::Region::FORET, 1, TANKS_EMBUSCADE}, {pixelroad::Region::CAMPAGNE, 0, 1}};
  for (const auto& cas : CAS) {
    float x, y;
    TEST_ASSERT_TRUE(placeDans(cas.region, x, y, 10));
    debuter(3);
    partie.placer(x, y, 0);
    Commande c;
    c.volant = 1;
    int embuscades = 0, max = 0;
    for (float t = 0; t < 26 && partie.etat() != Etat::FINI; t += DT) {
      partie.actualiser(DT, c);
      embuscades += (partie.evenements() & EVT_EMBUSCADE) != 0;
      if (partie.combat().nbArrives() > max) max = partie.combat().nbArrives();
      if (t < PREMIER_ENNEMI_S - 0.1f) TEST_ASSERT_EQUAL(0, max);
    }
    TEST_ASSERT_EQUAL(cas.embuscades, embuscades);
    TEST_ASSERT_GREATER_OR_EQUAL(cas.ennemis, max);
    TEST_ASSERT_LESS_OR_EQUAL(cas.ennemis + cas.embuscades, max);
  }
}

// La police vient en ville seulement, toujours sur une route ; elle prend une vie puis s'en va ; un obus la détruit ;
// hors de la ville, elle abandonne
void test_police() {
  float x, y;
  Commande c;
  c.volant = 1;
  int essais = 0, arrets = 0, detruites = 0;
  for (uint32_t g = 1; g < 60 && essais < 12; g++) {
    monde.initialiser(g * 7919, false, true);
    // Au milieu d'une rue
    bool trouve = false;
    pixelroad::Route r;
    for (int32_t i = -25; i < 25 && !trouve; i++)
      for (int32_t j = -25; j < 25 && !trouve; j++) {
        if (!monde.route(i, j, pixelroad::HORIZONTALE, r)) continue;
        Monde::point(r, 0.5f, x, y);
        trouve = monde.region(x, y) == pixelroad::Region::VILLE && monde.region(x + 150, y) == pixelroad::Region::VILLE &&
                 monde.region(x - 150, y) == pixelroad::Region::VILLE && monde.sol(x, y) != Sol::PONT;
      }
    if (!trouve) continue;
    essais++;
    debuter(g);
    partie.placer(x, y, 0);
    bool vue = false, arrete = false;
    for (float t = 0; t < 60 && partie.etat() != Etat::FINI && !arrete; t += DT) {
      const int vies = partie.vies();
      partie.actualiser(DT, c);
      if (t < POLICE_ARRIVE_S) TEST_ASSERT_EQUAL(0, partie.police().nombre());
      for (int k = 0; k < pixelroad::MAX_POLICE; k++) {
        const auto& p = partie.police().patrouille(k);
        if (!p.active) continue;
        vue = true;
        TEST_ASSERT_TRUE(pixelroad::estRoute(monde.sol(p.x, p.y)));
      }
      if (partie.evenements() & EVT_ARRETE) {
        arrete = true;
        arrets++;
        TEST_ASSERT_LESS_THAN(vies, partie.vies());
      }
    }
    if (!vue) continue;
    // Un obus tiré dessus de tout près
    partie.repartir();
    partie.placer(x, y, 0);
    for (float t = 0; t < 40 && partie.etat() != Etat::FINI && partie.police().nombre() == 0; t += DT) partie.actualiser(DT, c);
    for (int k = 0; k < pixelroad::MAX_POLICE && partie.etat() == Etat::COURSE; k++) {
      const auto& p = partie.police().patrouille(k);
      if (!p.active) continue;
      const int n = partie.combat().detruits();
      partie.placer(p.x, p.y + 14, 0);
      if (!partie.tirer()) continue;
      for (int l = 0; l < 10 && partie.combat().detruits() == n; l++) partie.actualiser(DT, {});
      detruites += partie.combat().detruits() > n;
      break;
    }
    // Loin de la ville : plus aucune
    partie.placer(1e4f, 1e4f, 0);
    for (int k = 0; k < 5; k++) partie.actualiser(DT, {});
    TEST_ASSERT_EQUAL(0, partie.police().nombre());
  }
  printf("  %d villes : %d arrets, %d detruites\n", essais, arrets, detruites);
  TEST_ASSERT_GREATER_THAN(6, essais);
  TEST_ASSERT_GREATER_THAN(essais / 3, arrets);
  TEST_ASSERT_GREATER_THAN(essais / 3, detruites);
}

// Un buisson s'écrase sous le tank (une seule fois) et se repeint aplati ; il n'a jamais gêné
void test_buisson_ecrase() {
  static Decor decor;
  static Lave lave;
  static std::vector<uint8_t> mem(pixelroad::Tuiles::tailleMemoire());
  static pixelroad::Tuiles tuiles;
  monde.initialiser(7919, false, true);
  tuiles.initialiser(&monde, mem.data());
  static pixelroad::Objet objets[pixelroad::MAX_OBJETS];
  int essais = 0;
  for (int32_t j = -10; j <= 10; j++)
    for (int32_t i = -10; i <= 10; i++) {
      const int n = monde.objets(i, j, objets);
      for (int k = 0; k < n; k++) {
        const pixelroad::Objet o = objets[k];
        if (o.type != pixelroad::TypeObjet::BUISSON) continue;
        const int lx = (int)floorf(o.x) - i * 64, ly = (int)floorf(o.y) - j * 64;
        if (lx < 6 || ly < 6 || lx > 57 || ly > 57) continue;
        essais++;
        lave.commencer(1, o.x, o.y);
        decor.commencer(monde, o.x, o.y);
        int nb = 0;
        auto compter = [&](float cx, float cy, pixelroad::TypeObjet type) { nb += type == pixelroad::TypeObjet::BUISSON && cx == o.x && cy == o.y; };
        decor.ecraser(o.x + 20, o.y, compter);
        TEST_ASSERT_EQUAL(0, nb);
        decor.ecraser(o.x + 5, o.y, compter);
        decor.ecraser(o.x, o.y, compter);
        TEST_ASSERT_EQUAL(1, nb);
        TEST_ASSERT_FALSE(decor.arreteObus(o.x, o.y, lave));
        tuiles.fenetre(i, j);
        static uint16_t avant[4096], apres[4096];
        std::copy_n(tuiles.exiger(i, j), 4096, avant);
        tuiles.ecraser(o.x, o.y, pixelroad::TypeObjet::BUISSON);
        std::copy_n(tuiles.pixels(i, j), 4096, apres);
        int changes = 0;
        for (int p = 0; p < 4096; p++) {
          if (avant[p] == apres[p]) continue;
          changes++;
          TEST_ASSERT_TRUE(abs(p % 64 - lx) <= 5 && abs(p / 64 - ly) <= 5);  // le reste ne bouge pas
        }
        TEST_ASSERT_GREATER_THAN(8, changes);
        tuiles.ecraser(o.x, o.y, pixelroad::TypeObjet::BUISSON);  // refaire ne change rien
        TEST_ASSERT_EQUAL_HEX16_ARRAY(apres, tuiles.pixels(i, j), 4096);
      }
    }
  TEST_ASSERT_GREATER_THAN(10, essais);
}

// Lacs : en suivant une route, des mines aux entrées des ponts, jamais sur le pont ni à l'écran quand elles sont posées,
// et toujours la place de passer à côté ; ailleurs, aucune
void test_ponts_mines() {
  int posees = 0, essais = 0;
  for (uint32_t g = 1; g < 40; g++) {
    monde.initialiser(g * 7919, false, true);
    for (int32_t j = -20; j < 20; j += 3)
      for (int32_t i = -20; i < 20; i += 3) {
        pixelroad::Route r;
        float x, y;
        if (!monde.route(i, j, pixelroad::HORIZONTALE, r)) continue;
        Monde::point(r, 0.5f, x, y);
        if (monde.region(x, y) != pixelroad::Region::LACS || monde.sol(x, y) == Sol::PONT) continue;
        if (++essais > 150) continue;
        debuter(g);
        partie.placer(x, y, 0);
        Commande c;
        c.volant = 1;
        for (float t = 0; t < PREMIER_ENNEMI_S - 0.5f; t += 0.1f) partie.actualiser(0.1f, c);
        TEST_ASSERT_EQUAL(0, partie.combat().minesEnnemies());
        for (int k = 0; k < 60 && partie.etat() == Etat::COURSE; k++) partie.actualiser(DT, c);
        posees += partie.combat().minesEnnemies();
        TEST_ASSERT_LESS_OR_EQUAL(MINES_PONTS, partie.combat().minesEnnemies());
        TEST_ASSERT_FALSE(partie.combat().evenements() & EVT_MINE);
      }
  }
  TEST_ASSERT_GREATER_THAN(50, essais);
  TEST_ASSERT_GREATER_THAN(20, posees);
  // Au milieu de la route, du côté libre : le tank passe sans la toucher
  TEST_ASSERT_TRUE(MINE_COTE + 1 > RAYON_TANK + 2.5f);
}

// 2 min de jour, 30 s de dégradé, 2 min de nuit, 30 s de dégradé ; jamais de saut
void test_jour_et_nuit() {
  TEST_ASSERT_EQUAL_FLOAT(0, partDeNuit(0));
  TEST_ASSERT_EQUAL_FLOAT(0, partDeNuit(119));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.5f, partDeNuit(135));
  TEST_ASSERT_EQUAL_FLOAT(1, partDeNuit(151));
  TEST_ASSERT_EQUAL_FLOAT(1, partDeNuit(269));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.5f, partDeNuit(285));
  TEST_ASSERT_EQUAL_FLOAT(0, partDeNuit(301));
  for (float t = 0; t < 900; t += DT) TEST_ASSERT_TRUE(fabsf(partDeNuit(t + DT) - partDeNuit(t)) < 0.002f);
  Obscurite o;
  TEST_ASSERT_TRUE(o.jour());
  int avant[3] = {31, 63, 31};
  for (int n = 1; n <= 64; n++) {
    o.regler(n / 64.0f);
    const uint16_t c = o.vu(0xFFFF);
    const int v[3] = {c >> 11, (c >> 5) & 63, c & 31};
    for (int k = 0; k < 3; k++) {
      TEST_ASSERT_TRUE(v[k] <= avant[k] && avant[k] - v[k] <= 2);
      avant[k] = v[k];
    }
  }
  // Pleine nuit : les couleurs de Pixel Road, à une nuance près
  for (uint32_t c = 0; c < 0x10000; c += 7) {
    const uint16_t a = o.vu(c), b = pixelroad::enNuit(c);
    TEST_ASSERT_TRUE(abs((a >> 11) - (b >> 11)) <= 1 && abs(((a >> 5) & 63) - ((b >> 5) & 63)) <= 1 && abs((a & 31) - (b & 31)) <= 1);
  }
  static uint16_t image[64 * 64];
  std::fill_n(image, 64 * 64, o.vu(0x4C48));
  const uint16_t sombre = image[0];
  eclairerHalo(image, 64, 64, 60, 32, 20, 1);  // coupé par le bord
  TEST_ASSERT_GREATER_THAN(sombre, image[32 * 64 + 60]);
  TEST_ASSERT_EQUAL_HEX16(sombre, image[32 * 64 + 30]);
}

// Lieux gardés : repris à l'identique, postes refermés ; refusés pour un autre monde ou une autre version
void test_lieux_gardes() {
  static Monde autre;
  static RechercheLieu r, repris;
  static Postes po, poRepris;
  static LieuxGardes g;
  monde.initialiser(4107514405u, false, true);
  Base b;
  placerBase(monde, b);
  r.commencer(monde, b.dx, b.dy);
  TEST_ASSERT_TRUE(r.terminer());
  po.commencer(monde, b.dx, b.dy, r.lieux(), NB_CRISTAUX);
  while (po.avancer()) {
  }
  po.ouvrir(0);
  garder(g, monde.graine(), r, po);
  poRepris.vider();
  TEST_ASSERT_TRUE(reprendre(g, monde, repris, poRepris));
  TEST_ASSERT_TRUE(repris.trouve());
  TEST_ASSERT_FALSE(repris.avancer());
  TEST_ASSERT_FALSE(poRepris.avancer());
  TEST_ASSERT_EQUAL_MEMORY(r.lieux(), repris.lieux(), NB_REGIONS * sizeof(Lieu));
  TEST_ASSERT_EQUAL(po.nb(), poRepris.nb());
  TEST_ASSERT_GREATER_THAN(0, po.nb());
  TEST_ASSERT_EQUAL_FLOAT(po.poste(po.nb() - 1).tx, poRepris.poste(po.nb() - 1).tx);
  TEST_ASSERT_FALSE(poRepris.poste(0).ouvert);
  autre.initialiser(7, false, true);
  TEST_ASSERT_FALSE(reprendre(g, autre, repris, poRepris));
  g.graine = autre.graine();  // lieux d'un autre monde sous le bon numéro : plus sur leur route
  TEST_ASSERT_FALSE(reprendre(g, autre, repris, poRepris));
  g.graine = monde.graine();
  g.version++;
  TEST_ASSERT_FALSE(reprendre(g, monde, repris, poRepris));
}

// Un arbre gêne une place à prendre, pas un tank qui roule : écrasé, les obus passent et il est peint couché ;
// le joueur est ralenti, avec l'événement pour le son
void test_arbre_ecrase() {
  static Decor decor;
  static Lave lave;
  static std::vector<uint8_t> mem(pixelroad::Tuiles::tailleMemoire());
  static pixelroad::Tuiles tuiles;
  monde.initialiser(7919, false, true);
  tuiles.initialiser(&monde, mem.data());
  static pixelroad::Objet objets[pixelroad::MAX_OBJETS];
  int essais = 0, sapins = 0, arbres = 0;
  for (int32_t j = -15; j <= 15; j++)
    for (int32_t i = -15; i <= 15; i++) {
      const int n = monde.objets(i, j, objets);
      for (int k = 0; k < n && essais < 40; k++) {
        const pixelroad::Objet o = objets[k];
        if (o.type != pixelroad::TypeObjet::ARBRE && o.type != pixelroad::TypeObjet::SAPIN) continue;
        const int lx = (int)floorf(o.x) - i * 64, ly = (int)floorf(o.y) - j * 64;
        if (lx < 8 || ly < 8 || lx > 55 || ly > 55 || monde.sol(o.x, o.y) == Sol::EAU) continue;
        essais++;
        (o.type == pixelroad::TypeObjet::SAPIN ? sapins : arbres)++;
        lave.commencer(1, o.x, o.y);
        decor.commencer(monde, o.x, o.y);
        TEST_ASSERT_FALSE(decor.libre(o.x, o.y, lave));
        TEST_ASSERT_TRUE(decor.arreteObus(o.x, o.y, lave));
        int nb = 0;
        decor.ecraser(o.x, o.y, [&](float cx, float cy, pixelroad::TypeObjet type) { nb += type == o.type && cx == o.x && cy == o.y; });
        TEST_ASSERT_EQUAL(1, nb);
        TEST_ASSERT_FALSE(decor.arreteObus(o.x, o.y, lave));
        tuiles.fenetre(i, j);
        static uint16_t avant[4096], apres[4096];
        tuiles.exiger(i, j);
        memcpy(avant, tuiles.pixels(i, j), sizeof(avant));
        tuiles.ecraser(o.x, o.y, o.type);
        memcpy(apres, tuiles.pixels(i, j), sizeof(apres));
        TEST_ASSERT_TRUE(memcmp(avant, apres, sizeof(avant)) != 0);
        tuiles.ecraser(o.x, o.y, o.type);
        TEST_ASSERT_EQUAL_MEMORY(apres, tuiles.pixels(i, j), sizeof(apres));
      }
    }
  TEST_ASSERT_GREATER_THAN(0, arbres);
  TEST_ASSERT_GREATER_THAN(0, sapins);
}

// Un ennemi qui force un arbre est freiné d'un coup, comme le joueur
void test_ennemi_freine() {
  debuter(1);
  Combat& c = const_cast<Combat&>(partie.combat());
  for (float t = 0; t < 40 && !c.nbEnnemis(); t += 0.1f) {
    Commande d;
    d.volant = 1;
    partie.actualiser(0.1f, d);
  }
  int k = 0;
  while (k < MAX_ENNEMIS && !c.ennemi(k).actif) k++;
  TEST_ASSERT_LESS_THAN(MAX_ENNEMIS, k);
  const float avant = c.ennemi(k).vitesse;
  c.freiner(k);
  TEST_ASSERT_EQUAL_FLOAT(avant * ARBRE_RALENTIT, c.ennemi(k).vitesse);
  c.freiner(k);  // pas deux fois de suite
  TEST_ASSERT_EQUAL_FLOAT(avant * ARBRE_RALENTIT, c.ennemi(k).vitesse);
  TEST_ASSERT_EQUAL_FLOAT(RALENTI_ARBRE_S, c.ennemi(k).ralenti);
}

// À la base : jamais d'ennemi dans la zone de paix, même s'il en arrive autour, et le joueur ne perd rien
void test_base_en_paix() {
  int vus = 0;
  for (int g = 1; g <= 6; g++) {
    TEST_ASSERT_TRUE(chercher(g * 7919));
    partie.commencer(monde, g, LOIN_DE_TOUT, base);
    Commande c;
    c.volant = 0.2f;
    while (partie.duree() < 30) {
      if ((int)(partie.duree() / DT) % 100 == 0 && partie.combat().nbEnnemis() < 2)
        partie.combatModifiable().ajouterEnnemi(base.dx, base.dy + RAYON_PAIX + 15, 0);
      partie.actualiser(DT, c);
      for (int k = 0; k < MAX_ENNEMIS; k++) {
        const Ennemi& e = partie.combat().ennemi(k);
        if (!e.actif) continue;
        vus++;
        TEST_ASSERT_TRUE(hypotf(e.tank.x - base.dx, e.tank.y - base.dy) >= RAYON_PAIX - 0.1f);
      }
    }
    TEST_ASSERT_EQUAL(VIES, partie.vies());
  }
  TEST_ASSERT_GREATER_THAN(100, vus);
}

void test_dessin() {
  static uint16_t image[128 * 128 + 2];
  memset(image, 0, sizeof(image));
  image[128 * 128] = 0x1234;
  static Lave lave;
  const uint16_t eau[4] = {1, 2, 3, 4};
  lave.commencer(1, 0, 0);
  for (int32_t j = -12; j < 12; j++)
    for (int32_t i = -12; i < 12; i++) lave.poser(i, j, Lave::BRULANTE);
  image[0] = 2;  // eau : jamais recouverte
  dessinerLave(image, 128, 128, -64, -64, lave, eau, 1000);
  TEST_ASSERT_EQUAL(2, image[0]);
  for (int k = 1; k < 128 * 128; k++) TEST_ASSERT_TRUE(image[k] != 0);
  const uint8_t vert[3] = {0, 255, 0};
  for (float x : {-20.0f, 0.0f, 64.0f, 127.0f, 140.0f}) {  // rien n'écrit hors de l'image
    dessinerTank(image, 128, 128, x, 128 - x, x, x, vert);
    dessinerCoeur(image, 128, 128, (int)x, (int)x, true);
    dessinerCristal(image, 128, 128, (int)x, (int)x, 0x07E0, x);
    Base b;
    b.x = b.y = x;
    const uint16_t cristaux[6] = {0x07E0, 0, 0, 0, 0, 0};
    dessinerBase(image, 128, 128, 0, 0, b, vert, cristaux, x, true);
  }
  TEST_ASSERT_EQUAL(0x1234, image[128 * 128]);
}

// ---------- Combat ----------
namespace {
// Terrain dégagé : place libre de 110 px devant (vers la droite), tank posé tourné vers la droite
bool placeDegagee(float& px, float& py) {
  monde.initialiser(7, false, true);
  debuter(1);
  for (int k = 0; k < 4000; k++) {
    const float x = (k % 63) * 19 - 600, y = (k / 63) * 19 - 600;
    partie.placer(x, y, 1.5707963f);
    bool ok = true;
    for (int d = -16; d <= 60 && ok; d += 4) ok = partie.libre(x + d, y);
    if (!ok) continue;
    px = x;
    py = y;
    return true;
  }
  return false;
}
void demarrer() {
  Commande c;
  c.gaz = 0.11f;
  partie.actualiser(DT, c);
}
}  // namespace

void test_tir_et_munitions() {
  float x, y;
  TEST_ASSERT_TRUE(placeDegagee(x, y));
  TEST_ASSERT_FALSE(partie.tirer());  // pas encore partie
  demarrer();
  partie.combatModifiable().ajouterEnnemi(x + 40, y, 1.5707963f);  // il tourne le dos
  TEST_ASSERT_TRUE(partie.tirer());
  TEST_ASSERT_FALSE(partie.tirer());  // trop tôt
  TEST_ASSERT_EQUAL(OBUS_MAX - 1, partie.combat().obus());
  uint16_t evt = 0;
  for (int k = 0; k < 25; k++) {
    partie.actualiser(DT, {});
    evt |= partie.combat().evenements();
  }
  TEST_ASSERT_TRUE(evt & EVT_TOUCHE);
  TEST_ASSERT_EQUAL(1, partie.combat().ennemi(0).vies);
  partie.combatModifiable().poserCoeur(x, y);  // sur le joueur : ramassé, pas plus de VIES
  partie.actualiser(DT, {});
  TEST_ASSERT_TRUE(partie.combat().evenements() & EVT_COEUR);
  TEST_ASSERT_EQUAL(VIES, partie.vies());
  static Decor decorVide;
  decorVide.commencer(monde, x, y);
  for (int k = 0; k < (int)(RETOUR_OBUS_S / DT) + 5; k++) partie.combatModifiable().actualiser(DT, monde, decorVide, partie.lave(), partie.tank(), 5, 0, 0, true);
  TEST_ASSERT_EQUAL(OBUS_MAX, partie.combat().obus());
}

void test_mine_du_joueur() {
  float x, y;
  TEST_ASSERT_TRUE(placeDegagee(x, y));
  demarrer();
  TEST_ASSERT_TRUE(partie.poserMine());
  for (int k = 0; k < 60; k++) partie.actualiser(DT, {});
  TEST_ASSERT_EQUAL(VIES, partie.vies());  // sans danger pour celui qui l'a posée
  partie.combatModifiable().ajouterEnnemi(partie.tank().x - 10, y, 0);
  partie.actualiser(DT, {});
  TEST_ASSERT_TRUE(partie.combat().evenements() & EVT_DETRUIT);  // d'un coup
  TEST_ASSERT_EQUAL(1, partie.combat().detruits());
}

void test_ennemi_brule() {
  float x, y;
  TEST_ASSERT_TRUE(placeDegagee(x, y));
  demarrer();
  partie.combatModifiable().ajouterEnnemi(x + 40, y, 0);
  for (int32_t j = -6; j <= 6; j++)
    for (int32_t i = -4; i <= 8; i++)
      partie.laveModifiable().poser(Lave::caseDe(x + 40) + i, Lave::caseDe(y) + j, i >= -3 ? Lave::BRULANTE : Lave::RIEN);
  int detruit = 0;
  for (int k = 0; k < 100; k++) {
    partie.actualiser(DT, {});
    detruit += (partie.combat().evenements() & EVT_DETRUIT) != 0;
  }
  TEST_ASSERT_EQUAL(1, detruit);
}

// Longues parties : ennemis jamais dans l'eau ni dans le décor, ni par-dessus le joueur ; ils arrivent
// hors de l'écran, tirent, et touchent un joueur immobile sans lui enlever 2 vies d'un coup
void test_ennemis() {
  int vols = 0, mines = 0, tirs = 0, coups = 0, max = 0, horsLave = 0, images = 0;
  for (int g = 0; g < 8; g++) {
    monde.initialiser(500 + g * 31, false, true);
    debuter(g + 3, lieuEn(monde.depart().x + 230, monde.depart().y));
    Commande c;
    c.volant = 0.2f;
    bool avant[MAX_ENNEMIS] = {};
    while (enCours() && partie.duree() < 60) {
      const int vies = partie.vies();
      partie.actualiser(DT, c);
      const uint16_t evt = partie.combat().evenements();
      tirs += (evt & EVT_TIR_ENNEMI) != 0;
      coups += (evt & EVT_COUP) != 0;
      TEST_ASSERT_TRUE(partie.vies() >= vies - 2);
      max = partie.combat().nbEnnemis() > max ? partie.combat().nbEnnemis() : max;
      for (int k = 0; k < MAX_ENNEMIS; k++) {
        const Ennemi& e = partie.combat().ennemi(k);
        if (e.actif) {
          const float dx = fabsf(e.tank.x - partie.tank().x), dy = fabsf(e.tank.y - partie.tank().y);
          if (!avant[k]) TEST_ASSERT_TRUE(hypotf(dx, dy) > 95);
          TEST_ASSERT_TRUE(hypotf(dx, dy) > 8.5f);
          TEST_ASSERT_TRUE(partie.libre(e.tank.x, e.tank.y));
          images++;
          horsLave += !partie.lave().brule(e.tank.x, e.tank.y);
        }
        avant[k] = e.actif;
      }
    }
    mines += partie.combat().minesEnnemies();
    vols += partie.combat().vols();
  }
  printf("  %d caisses volees\n", vols);
  TEST_ASSERT_GREATER_THAN(0, vols);
  printf("  %d mines ennemies\n", mines);
  TEST_ASSERT_GREATER_THAN(5, mines);
  printf("  %d tirs, %d coups, %d ennemis au plus, hors de la lave %d %% du temps\n", tirs, coups, max, 100 * horsLave / images);
  TEST_ASSERT_GREATER_THAN(10, tirs);
  TEST_ASSERT_GREATER_THAN(3, coups);
  TEST_ASSERT_GREATER_THAN(90, 100 * horsLave / images);
}

// Coincé contre un obstacle : remis ailleurs, en sécurité, et on peut rouler ; refusé sans contact
void test_depannage() {
  int faits = 0, demandes = 0, roulent = 0;
  for (int g = 0; g < 60; g++) {
    monde.initialiser(900 + g * 17, false, true);
    debuter(g + 1);
    TEST_ASSERT_FALSE(partie.depanner());
    Commande c;
    c.gaz = 1;
    c.volant = (g % 5 - 2) * 0.05f;
    bool bloque = false;
    float attente = 0;
    while (enCours() && partie.duree() < 25 && !bloque) {
      partie.actualiser(DT, c);
      attente = hypotf(partie.tank().vx, partie.tank().vy) < 1 ? attente + DT : 0;
      bloque = attente > 0.5f;
    }
    if (!bloque || partie.etat() == Etat::FINI) continue;
    demandes++;
    const float x = partie.tank().x, y = partie.tank().y;
    if (!partie.depanner()) continue;
    faits++;
    TEST_ASSERT_TRUE(hypotf(partie.tank().x - x, partie.tank().y - y) >= DEPANNAGE_MIN - 0.1f);
    TEST_ASSERT_TRUE(partie.libre(partie.tank().x, partie.tank().y));
    TEST_ASSERT_TRUE(partie.lave().etat(Lave::caseDe(partie.tank().x), Lave::caseDe(partie.tank().y)) < Lave::ANNONCEE);
    TEST_ASSERT_FALSE(partie.depanner());  // pas deux fois de suite
    const float x2 = partie.tank().x, y2 = partie.tank().y;
    c.volant = 0;
    for (int k = 0; k < 40; k++) partie.actualiser(DT, c);
    roulent += hypotf(partie.tank().x - x2, partie.tank().y - y2) > 12;
  }
  printf("  %d coinces, %d depannes, %d repartent tout droit\n", demandes, faits, roulent);
  TEST_ASSERT_GREATER_THAN(10, demandes);
  TEST_ASSERT_EQUAL(demandes, faits);
  TEST_ASSERT_GREATER_THAN(faits * 8 / 10, roulent);
}

// Le tank revient se coincer au même endroit : la 2e fois, il est remis loin du premier point
void test_depannage_repete() {
  int faits = 0;
  for (int g = 0; g < 80; g++) {
    monde.initialiser(900 + g * 17, false, true);
    debuter(g + 1);
    Commande c;
    c.gaz = 1;
    float attente = 0;
    while (enCours() && partie.duree() < 20 && attente < 0.3f) {
      partie.actualiser(DT, c);
      attente = hypotf(partie.tank().vx, partie.tank().vy) < 1 ? attente + DT : 0;
    }
    const float x = partie.tank().x, y = partie.tank().y, angle = partie.tank().angle;
    if (attente < 0.3f || !partie.depanner()) continue;
    const float ax = partie.tank().x, ay = partie.tank().y;
    partie.placer(x, y, angle);
    for (int k = 0; k < 160; k++) partie.actualiser(DT, c);
    if (partie.etat() == Etat::FINI || !partie.depanner()) continue;
    faits++;
    TEST_ASSERT_TRUE(hypotf(partie.tank().x - ax, partie.tank().y - ay) >= ECART_DEPANNAGES);
  }
  printf("  %d depannages repetes, tous ailleurs\n", faits);
  TEST_ASSERT_GREATER_THAN(15, faits);
}

// Joueur qui roule : les ennemis arrivent surtout devant lui
void test_arrivees_devant() {
  int devant = 0, total = 0;
  for (int g = 0; g < 60; g++) {
    monde.initialiser(3000 + g * 37, false, true);
    debuter(g + 1);
    Commande c;
    c.gaz = 1;
    bool avant[MAX_ENNEMIS] = {};
    while (enCours() && partie.duree() < 40) {
      const pixelroad::Voiture v = partie.tank();
      c.volant = hypotf(v.vx, v.vy) < 5 ? 1 : 0;  // tourne quand il est bloqué
      partie.actualiser(DT, c);
      for (int k = 0; k < MAX_ENNEMIS; k++) {
        const Ennemi& e = partie.combat().ennemi(k);
        if (e.actif && !avant[k] && hypotf(v.vx, v.vy) > 25) {
          total++;
          devant += (e.tank.x - v.x) * v.vx + (e.tank.y - v.y) * v.vy > 0;
        }
        avant[k] = e.actif;
      }
    }
  }
  printf("  %d arrivees, %d devant\n", total, devant);
  TEST_ASSERT_GREATER_THAN(10, total);
  TEST_ASSERT_GREATER_THAN(total * 7 / 10, devant);
}

// Caisses : contenu toujours utile, plafonds respectés ; elles apparaissent sur un endroit libre
void test_caisses() {
  float x, y;
  TEST_ASSERT_TRUE(placeDegagee(x, y));
  demarrer();
  Combat& c = partie.combatModifiable();
  c.ouvrir(Contenu::OBUS, VIES);  // tout est plein : des points
  TEST_ASSERT_TRUE(c.contenu() == Contenu::POINTS);
  TEST_ASSERT_EQUAL(CAISSE_POINTS, partie.combat().points());
  c.ouvrir(Contenu::MINES, VIES - 1);  // munitions pleines, une vie de moins : un cœur
  TEST_ASSERT_TRUE(c.contenu() == Contenu::COEUR);
  TEST_ASSERT_TRUE(partie.poserMine());
  c.ouvrir(Contenu::COEUR, VIES);  // toutes ses vies, obus pleins : des mines
  TEST_ASSERT_TRUE(c.contenu() == Contenu::MINES);
  TEST_ASSERT_EQUAL(MINES_MAX, partie.combat().mines());
  TEST_ASSERT_TRUE(partie.tirer());
  c.ouvrir(Contenu::RECHARGE, 1);
  TEST_ASSERT_EQUAL(OBUS_MAX, partie.combat().obus());
  // Ramassée en touchant
  TEST_ASSERT_TRUE(partie.tirer() || partie.combat().obus() == OBUS_MAX);
  c.poserCaisse(partie.tank().x, partie.tank().y);
  partie.actualiser(DT, {});
  TEST_ASSERT_TRUE(partie.combat().evenements() & EVT_CAISSE);
  TEST_ASSERT_EQUAL(0, partie.combat().nbCaisses());

  int vues = 0, presLave = 0;
  for (int g = 0; g < 12; g++) {
    monde.initialiser(500 + g * 31, false, true);
    Lieu lieu = lieuEn(monde.depart().x + 70, monde.depart().y);
    preparerParcours(monde, lieu.x, lieu.y, lieu.parcours, atelier);
    debuter(g + 3, lieu);
    Commande cmd;
    cmd.gaz = 0.5f;
    cmd.volant = 0.15f;
    bool avant[PLACES_CAISSES] = {};
    int image = 0;
    while (enCours() && partie.duree() < 60) {
      if (++image % 240 == 0) partie.tirer();  // sans tirer, rien ne manque : pas de caisse
      partie.actualiser(DT, cmd);
      for (int k = 0; k < PLACES_CAISSES; k++) {
        float cx, cy;
        const bool la = partie.combat().caisse(k, cx, cy);
        if (la && !avant[k]) {
          vues++;
          TEST_ASSERT_TRUE(partie.libre(cx, cy));
          TEST_ASSERT_FALSE(partie.lave().brule(cx, cy));
          const int32_t i = Lave::caseDe(cx), j = Lave::caseDe(cy);
          bool pres = false;
          for (int b = -3; b <= 3; b++)
            for (int a = -3; a <= 3; a++) pres |= partie.lave().etat(i + a, j + b) >= Lave::ANNONCEE;
          presLave += pres;
        }
        avant[k] = la;
      }
    }
  }
  printf("  %d caisses, %d pres de la lave\n", vues, presLave);
  TEST_ASSERT_GREATER_THAN(20, vues);
  TEST_ASSERT_GREATER_THAN(2, presLave);
}

// Un ennemi emporte la caisse sur laquelle il roule, et la lâche quand il est détruit
void test_voleur() {
  float x, y;
  TEST_ASSERT_TRUE(placeDegagee(x, y));
  demarrer();
  Combat& c = partie.combatModifiable();
  c.ajouterEnnemi(x + 40, y, 1.5707963f);
  c.poserCaisse(x + 40, y);
  partie.actualiser(DT, {});
  TEST_ASSERT_TRUE(c.ennemi(0).voleur);
  TEST_ASSERT_EQUAL(0, c.nbCaisses());
  for (int n = 0; n < 6 && c.ennemi(0).actif; n++) {  // tirs à bout portant
    partie.placer(c.ennemi(0).tank.x - 18, c.ennemi(0).tank.y, 1.5707963f);
    partie.tirer();
    for (int k = 0; k < 30 && c.ennemi(0).actif; k++) partie.actualiser(DT, {});
  }
  TEST_ASSERT_FALSE(c.ennemi(0).actif);
  TEST_ASSERT_EQUAL(1, c.nbCaisses());
  // La caisse dorée : super bonus
  float cx = 0, cy = 0;
  for (int k = 0; k < PLACES_CAISSES; k++)
    if (c.caisse(k, cx, cy)) break;
  partie.placer(cx, cy, 0);
  partie.actualiser(DT, {});
  TEST_ASSERT_TRUE((c.evenements() & EVT_CAISSE) && (c.evenements() & EVT_COEUR));
  TEST_ASSERT_TRUE(c.contenu() == Contenu::SUPER);
  TEST_ASSERT_TRUE(c.mega() || c.rafale());
  TEST_ASSERT_EQUAL(OBUS_MAX, c.obus());
}

// Lave partout jusqu'à 150 px : le dépannage cherche plus loin
void test_depannage_lave_partout() {
  int faits = 0, essais = 0;
  for (int g = 0; g < 50; g++) {
    monde.initialiser(900 + g * 17, false, true);
    debuter(g + 1);
    Commande c;
    c.gaz = 1;
    float attente = 0;
    while (enCours() && partie.duree() < 20 && attente < 0.1f) {
      partie.actualiser(DT, c);
      attente = hypotf(partie.tank().vx, partie.tank().vy) < 1 ? attente + DT : 0;
    }
    if (attente < 0.1f) continue;
    essais++;
    const int32_t ci = Lave::caseDe(partie.tank().x), cj = Lave::caseDe(partie.tank().y);
    for (int32_t j = -18; j <= 18; j++)
      for (int32_t i = -18; i <= 18; i++)
        if (i * i + j * j < 18 * 18) partie.laveModifiable().poser(ci + i, cj + j, Lave::BRULANTE);
    if (!partie.depanner()) continue;
    faits++;
    TEST_ASSERT_FALSE(partie.lave().brule(partie.tank().x, partie.tank().y));
  }
  printf("  lave partout : %d depannes sur %d\n", faits, essais);
  TEST_ASSERT_GREATER_THAN(10, essais);
  TEST_ASSERT_EQUAL(essais, faits);
}

// Méga-obus : ne coûte pas d'obus, détruit tous les ennemis proches de l'explosion, pas les autres
void test_mega_obus() {
  float x, y;
  TEST_ASSERT_TRUE(placeDegagee(x, y));
  demarrer();
  Combat& c = partie.combatModifiable();
  c.ouvrir(Contenu::MEGA, VIES);
  TEST_ASSERT_TRUE(c.contenu() == Contenu::MEGA && c.mega());
  c.ouvrir(Contenu::MEGA, VIES - 1);  // un seul à la fois
  TEST_ASSERT_TRUE(c.contenu() == Contenu::COEUR);
  c.ajouterEnnemi(x + 35, y, 1.5707963f);
  c.ajouterEnnemi(x + 35, y + 12, 1.5707963f);
  c.ajouterEnnemi(x - 45, y, -1.5707963f);
  TEST_ASSERT_TRUE(partie.tirer());
  TEST_ASSERT_FALSE(c.mega());
  TEST_ASSERT_EQUAL(OBUS_MAX, c.obus());
  bool explose = false;
  for (int k = 0; k < 60 && !explose; k++) {
    partie.actualiser(DT, {});
    explose = c.evenements() & EVT_MEGA;
  }
  TEST_ASSERT_TRUE(explose);
  TEST_ASSERT_EQUAL(2, c.detruits());
  TEST_ASSERT_TRUE(c.ennemi(2).actif);
  // Traces au sol : une par explosion (méga = centre + 6 autour, 2 par ennemi détruit), une seule fois
  int traces = 0, grandes = 0;
  c.traces([&](float, float, int r) {
    traces++;
    grandes += r == TRACE_MINE;
  });
  TEST_ASSERT_EQUAL(1 + 6 + 2 * 2, traces);
  TEST_ASSERT_EQUAL(1, grandes);
  c.traces([&](float, float, int) { traces++; });
  TEST_ASSERT_EQUAL(11, traces);
}

// Trace d'explosion : centre noirci, rien hors du rayon, jamais l'eau
void test_noircir_pixel() {
  const uint16_t herbe = pixelroad::rgb565(90, 160, 60);
  uint16_t centre = herbe, loin = herbe, eau = pixelroad::EAU_REPERE;
  pixelroad::noircirPixel(centre, 10, 10, 0, 0, 5);
  pixelroad::noircirPixel(loin, 20, 10, 8, 0, 5);
  pixelroad::noircirPixel(eau, 10, 10, 0, 0, 5);
  TEST_ASSERT_TRUE((centre >> 5 & 63) < (herbe >> 5 & 63) / 3);
  TEST_ASSERT_EQUAL_HEX16(herbe, loin);
  TEST_ASSERT_EQUAL_HEX16(pixelroad::EAU_REPERE, eau);
}

// Mitraillette : une pression, COUPS_RAFALE coups, aucun obus dépensé ; détruit un ennemi devant
void test_rafale() {
  float x, y;
  TEST_ASSERT_TRUE(placeDegagee(x, y));
  demarrer();
  Combat& c = partie.combatModifiable();
  c.ouvrir(Contenu::RAFALE, VIES);
  TEST_ASSERT_TRUE(c.rafale());
  c.ouvrir(Contenu::MEGA, VIES - 1);  // une seule arme spéciale à la fois
  TEST_ASSERT_FALSE(c.mega());
  c.ajouterEnnemi(x + 35, y, 1.5707963f);
  TEST_ASSERT_TRUE(partie.tirer());
  TEST_ASSERT_FALSE(partie.tirer());  // déjà en train de tirer
  int coups = 0;
  for (int k = 0; k < 100; k++) {
    partie.actualiser(DT, {});
    coups += (c.evenements() & EVT_RAFALE) != 0;
  }
  TEST_ASSERT_EQUAL(COUPS_RAFALE, coups);
  TEST_ASSERT_EQUAL(OBUS_MAX, c.obus());
  TEST_ASSERT_FALSE(c.rafale() || c.enRafale());
  TEST_ASSERT_EQUAL(1, c.detruits());
}

// Traces des chenilles : sols meubles toujours, route seulement en pivotant ou en dérapant
void test_chenilles_selon_le_sol() {
  using pixelroad::GenreTrace;
  pixelroad::Voiture v;
  v.vy = -30;  // tout droit vers le haut
  TEST_ASSERT_EQUAL((int)GenreTrace::LEGERE, (int)traceChenilles(v, Sol::HERBE, 0));
  TEST_ASSERT_EQUAL((int)GenreTrace::LEGERE, (int)traceChenilles(v, Sol::SABLE, 0));
  TEST_ASSERT_EQUAL((int)GenreTrace::AUCUNE, (int)traceChenilles(v, Sol::ROUTE, 0));
  TEST_ASSERT_EQUAL((int)GenreTrace::GOMME, (int)traceChenilles(v, Sol::ROUTE, 3));     // pivote en roulant
  TEST_ASSERT_EQUAL((int)GenreTrace::GOMME, (int)traceChenilles(v, Sol::HERBE, 3));
  TEST_ASSERT_EQUAL((int)GenreTrace::AUCUNE, (int)traceChenilles(v, Sol::EAU, 3));
  TEST_ASSERT_EQUAL((int)GenreTrace::AUCUNE, (int)traceChenilles(v, Sol::PONT, 3));
  pixelroad::Voiture arret;
  TEST_ASSERT_EQUAL((int)GenreTrace::AUCUNE, (int)traceChenilles(arret, Sol::HERBE, 0));
  TEST_ASSERT_EQUAL((int)GenreTrace::GOMME, (int)traceChenilles(arret, Sol::BETON, 3));  // pivote sur place
  pixelroad::Voiture travers;
  travers.vx = 20;  // dérape vers la droite (tank tourné vers le haut)
  TEST_ASSERT_EQUAL((int)GenreTrace::GOMME, (int)traceChenilles(travers, Sol::ROUTE, 0));
}

// Deux bandes de part et d'autre de l'axe, à l'écartement des chenilles ; saut ou oubli = pas de trait
void test_chenilles_traits() {
  TracesChenilles t;
  pixelroad::Voiture v;
  v.x = 100;
  v.y = 100;
  v.vy = -60;
  int n = 0, dehors = 0;
  auto marquer = [&](float x, float, pixelroad::GenreTrace) {
    n++;
    const float e = fabsf(x - 100);
    if (e < ECART_CHENILLE - 1 || e > ECART_CHENILLE + 1) dehors++;
  };
  t.avancer(v, Sol::HERBE, 0.02f, marquer);  // première image : rien
  TEST_ASSERT_EQUAL(0, n);
  v.y -= 1.2f;
  t.avancer(v, Sol::HERBE, 0.02f, marquer);
  TEST_ASSERT_TRUE(n >= 4 * 3);
  TEST_ASSERT_EQUAL(0, dehors);
  n = 0;
  v.y -= 20;  // saut (dépannage)
  t.avancer(v, Sol::HERBE, 0.02f, marquer);
  TEST_ASSERT_EQUAL(0, n);
  t.oublier();
  v.y -= 1;
  t.avancer(v, Sol::HERBE, 0.02f, marquer);
  TEST_ASSERT_EQUAL(0, n);
  // Pivot sur place sur la route : marque
  pixelroad::Voiture p;
  p.x = p.y = 50;
  TracesChenilles tp;
  tp.avancer(p, Sol::ROUTE, 0.02f, marquer);
  p.angle = 0.1f;  // 5 rad/s
  tp.avancer(p, Sol::ROUTE, 0.02f, marquer);
  TEST_ASSERT_TRUE(n > 0);
}


// Distance au bord de la case la plus proche d'un état donné
void test_distance_lave() {
  static Lave lave;
  monde.initialiser(7, false, true);
  lave.commencer(1, 0, 0);
  TEST_ASSERT_TRUE(lave.distance(4, 4, Lave::BRULANTE, 8) < 0);
  lave.poser(3, 0, Lave::BRULANTE);  // x de 24 à 32
  lave.poser(0, 2, Lave::ANNONCEE);  // y de 16 à 24
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 20, lave.distance(4, 4, Lave::BRULANTE, 8));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 0, lave.distance(26, 4, Lave::BRULANTE, 8));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 12, lave.distance(4, 4, Lave::ANNONCEE, 8));
  TEST_ASSERT_TRUE(lave.distance(4, 4, Lave::BRULANTE, 1) < 0);  // trop loin pour la recherche
}

namespace {
// Un cactus du monde (cherché autour de l'origine dans quelques mondes)
bool trouverCactus(pixelroad::Objet& cactus) {
  for (uint32_t graine = 1; graine < 40; graine++) {
    monde.initialiser(graine, false, true);
    pixelroad::Objet objets[pixelroad::MAX_OBJETS];
    for (int32_t j = -12; j <= 12; j++)
      for (int32_t i = -12; i <= 12; i++) {
        const int n = monde.objets(i, j, objets);
        for (int k = 0; k < n; k++)
          if (objets[k].type == pixelroad::TypeObjet::CACTUS) {
            cactus = objets[k];
            bool seul = fabsf(cactus.x - (i + 0.5f) * 64) < 16 && fabsf(cactus.y - (j + 0.5f) * 64) < 16;
            for (int l = 0; l < n; l++) seul &= l == k || hypotf(objets[l].x - cactus.x, objets[l].y - cactus.y) > 16;
            if (!seul) continue;
            return true;
          }
      }
  }
  return false;
}
}  // namespace

// Un tank roule sur un cactus et l'écrase (une seule fois) : il ne gêne plus, un obus passe dessus.
// Debout, il gêne la place d'une caisse et arrête les obus
void test_cactus_ecrase() {
  static Decor decor;
  static Lave lave;
  pixelroad::Objet c;
  TEST_ASSERT_TRUE(trouverCactus(c));
  lave.commencer(1, c.x, c.y);
  decor.commencer(monde, c.x, c.y);
  TEST_ASSERT_FALSE(decor.libre(c.x, c.y, lave));
  TEST_ASSERT_TRUE(decor.libre(c.x, c.y, lave, true) || monde.sol(c.x, c.y) == Sol::EAU);
  TEST_ASSERT_TRUE(decor.arreteObus(c.x, c.y, lave));
  int n = 0;
  float ex = 0, ey = 0;
  auto compter = [&](float x, float y, pixelroad::TypeObjet) {
    n++;
    ex = x;
    ey = y;
  };
  decor.ecraser(c.x + 20, c.y, compter);  // trop loin
  TEST_ASSERT_EQUAL(0, n);
  decor.ecraser(c.x + RAYON_TANK + 1, c.y, compter);
  TEST_ASSERT_EQUAL(1, n);
  TEST_ASSERT_EQUAL_FLOAT(c.x, ex);
  TEST_ASSERT_EQUAL_FLOAT(c.y, ey);
  TEST_ASSERT_TRUE(decor.estEcrase(c.x, c.y));
  TEST_ASSERT_FALSE(decor.arreteObus(c.x, c.y, lave));
  decor.ecraser(c.x, c.y, compter);
  TEST_ASSERT_EQUAL(1, n);  // déjà écrasé
  decor.commencer(monde, c.x, c.y);  // nouveau tour : debout
  TEST_ASSERT_TRUE(decor.arreteObus(c.x, c.y, lave));
}

// Dans les tuiles : le cactus écrasé est repeint aplati et le reste quand sa tuile est refaite
void test_cactus_ecrase_tuiles() {
  static std::vector<uint8_t> mem(pixelroad::Tuiles::tailleMemoire());
  static pixelroad::Tuiles tuiles;
  pixelroad::Objet c;
  TEST_ASSERT_TRUE(trouverCactus(c));
  tuiles.initialiser(&monde, mem.data());
  const int32_t i = (int32_t)floorf(c.x / pixelroad::CASE), j = (int32_t)floorf(c.y / pixelroad::CASE);
  const int32_t lx = (int32_t)floorf(c.x) - i * pixelroad::CASE, ly = (int32_t)floorf(c.y) - j * pixelroad::CASE;
  tuiles.fenetre(i, j);
  const uint16_t debout = tuiles.exiger(i, j)[(ly - 2) * pixelroad::CASE + lx];  // haut du cactus
  tuiles.ecraser(c.x, c.y);
  const uint16_t ecrase = tuiles.pixels(i, j)[(ly - 2) * pixelroad::CASE + lx];
  TEST_ASSERT_NOT_EQUAL(debout, ecrase);
  tuiles.ecraser(c.x, c.y);  // refaire ne change rien
  TEST_ASSERT_EQUAL_HEX16(ecrase, tuiles.pixels(i, j)[(ly - 2) * pixelroad::CASE + lx]);
  // La fenêtre part loin (la tuile est reprise), puis revient : toujours écrasé
  tuiles.fenetre(i + 20, j);
  for (int32_t b = -2; b <= 2; b++)
    for (int32_t a = -2; a <= 2; a++) tuiles.exiger(i + 20 + a, j + b);
  TEST_ASSERT_NULL(tuiles.pixels(i, j));
  tuiles.fenetre(i, j);
  TEST_ASSERT_EQUAL_HEX16(ecrase, tuiles.exiger(i, j)[(ly - 2) * pixelroad::CASE + lx]);
  tuiles.vider();  // nouveau monde : oublié
  TEST_ASSERT_EQUAL_HEX16(debout, tuiles.exiger(i, j)[(ly - 2) * pixelroad::CASE + lx]);
}

// Pas de nouvelle caisse tant que le joueur a tout (munitions et vies) ; il en revient une dès qu'il tire
void test_caisse_seulement_si_manque() {
  float x, y;
  TEST_ASSERT_TRUE(placeDegagee(x, y));
  demarrer();
  while (partie.duree() < PREMIERE_CAISSE_S + 5 && partie.vies() == VIES) partie.actualiser(DT, {});
  TEST_ASSERT_EQUAL(VIES, partie.vies());
  TEST_ASSERT_EQUAL(0, partie.combat().nbCaisses());
  TEST_ASSERT_TRUE(partie.tirer());
  const float debut = partie.duree();
  while (partie.duree() < debut + 3 && partie.combat().nbCaisses() == 0) partie.actualiser(DT, {});
  TEST_ASSERT_EQUAL(1, partie.combat().nbCaisses());
}

// Le volcan : toujours trouvé, au même endroit, loin de la base et des cristaux ; le gros tank chef, les boules de feu ;
// atteindre le cratère gagne, et une défaite y ramène
// De jour, avant la première nuit, les couleurs ne changent pas (mémoire de l'arène pas remise à zéro)
void test_couleurs_de_jour() {
  alignas(Obscurite) static uint8_t memoire[sizeof(Obscurite)];
  memset(memoire, 0xA5, sizeof(memoire));
  const Obscurite* o = new (memoire) Obscurite;
  TEST_ASSERT_TRUE(o->jour());
  for (uint32_t c = 0; c < 65536; c++) TEST_ASSERT_EQUAL_HEX16(c, o->vu((uint16_t)c));
}

void test_volcan() {
  static RechercheLieu volcan, autre;
  int proches = 0, essais = 0;
  float ecartMax = 0;
  auto chercher = [](RechercheLieu& r) {
    r.commencer(monde, base.dx, base.dy, TOUTES_LES_REGIONS, DISTANCE_VOLCAN, recherche.lieux(), NB_CRISTAUX, false);
    while (!r.premier() && r.avancer()) {
    }
    return r.premier();
  };
  for (uint32_t g = 1; essais < 20; g++) {
    monde.initialiser(g * 7919, false, true);
    placerBase(monde, base);
    recherche.commencer(monde, base.dx, base.dy);
    if (!recherche.terminer()) continue;
    essais++;
    const Lieu* l = chercher(volcan);
    if (!l) {
      proches++;
      continue;
    }
    TEST_ASSERT_TRUE(hypotf(l->x - base.dx, l->y - base.dy) >= DISTANCE_VOLCAN);
    for (int k = 0; k < NB_CRISTAUX; k++)
      TEST_ASSERT_TRUE(hypotf(l->x - recherche.lieux()[k].x, l->y - recherche.lieux()[k].y) >= ENTRE_CRISTAUX);
    // L'île : la ronde du chef et les gardiens sont libres, le bout du pont est sur la terre ferme
    static Decor decor;
    static Lave lave;
    lave.commencer(1, l->x, l->y);
    decor.commencer(monde, l->x, l->y);
    decor.montagne(l->x, l->y, false);
    for (int dx = -(int)RONDE_CHEF; dx <= RONDE_CHEF; dx += 2) TEST_ASSERT_TRUE(decor.libre(l->x + dx, l->y + DEVANT_CHEF, lave, true));
    for (int g = 0; g < MAX_GARDIENS; g++)
      for (const Point& p : l->parcours.postes[g]) {
        TEST_ASSERT_TRUE(decor.libre(p.x, p.y, lave, true));
        ecartMax = fmaxf(ecartMax, fabsf(p.y - l->y - (g < 2 ? 118 : g < 4 ? 52 : 18)));
      }
    for (float dy = 8; dy < 125; dy += 1) TEST_ASSERT_TRUE(decor.libre(l->x, l->y + dy, lave, true));  // tout droit jusqu'à la grotte
    // Une seule entrée : ailleurs, l'eau (ou la montagne) fait tout le tour
    for (int a = 0; a < 360; a++) {
      const float ux = sinf(a * 0.0174533f), uy = cosf(a * 0.0174533f);
      bool passe = true;
      for (float d = 60; d < 110; d += 1) passe &= decor.libre(l->x + ux * d, l->y + uy * d, lave, true);
      TEST_ASSERT_EQUAL(a <= 3 || a >= 357, passe && (a < 5 || a > 355));
      if (a > 10 && a < 350) TEST_ASSERT_FALSE(passe);
    }
    TEST_ASSERT_TRUE(decor.sol(l->x, l->y - 85) == Sol::EAU);  // derrière la montagne
    if (essais > 3) continue;
    const Lieu* m = chercher(autre);
    TEST_ASSERT_EQUAL_FLOAT(l->x, m->x);
    TEST_ASSERT_EQUAL_FLOAT(l->y, m->y);
  }
  TEST_ASSERT_EQUAL(0, proches);
  printf("  volcan : gardiens a %.0f px au plus de leur place voulue\n", ecartMax);

  const Lieu l = *chercher(volcan);
  Commande c;
  c.volant = 0.2f;
  partie.commencer(monde, 3, recherche.lieux(), NB_CRISTAUX, TOUS_LES_CRISTAUX, base);
  partie.viserVolcan(l);
  partie.actualiser(DT, c);
  TEST_ASSERT_TRUE(partie.auVolcan() && !partie.volcanEteint());
  TEST_ASSERT_EQUAL(MAX_GARDIENS + 1, partie.combat().nbGardiens());
  TEST_ASSERT_EQUAL_FLOAT(l.x, partie.cristal().x);
  // Près de la grotte : des boules de feu, et le chef est là
  partie.placer(l.x, l.y + 30, 0);
  int annonces = 0, chef = 0;
  for (int k = 0; k < 300 && partie.etat() == Etat::COURSE; k++) {
    partie.actualiser(DT, Commande());
    partie.lave().jetsAnnonces([&](float x, float y, float part) {
      annonces++;
      TEST_ASSERT_TRUE(part >= 0 && hypotf(x - l.x, y - l.y) > 2 * TAILLE_LAVE);
    });
  }
  TEST_ASSERT_GREATER_THAN(0, annonces);
  for (int k = 0; k < MAX_ENNEMIS; k++) chef += partie.combat().ennemi(k).actif && partie.combat().ennemi(k).chef;
  TEST_ASSERT_EQUAL(1, chef);
  // Défaite : on repart de la base, le volcan reste le but, gardiens et chef revenus
  partie.repartir();
  partie.actualiser(DT, c);
  TEST_ASSERT_TRUE(partie.auVolcan());
  TEST_ASSERT_EQUAL(MAX_GARDIENS + 1, partie.combat().nbGardiens());
  TEST_ASSERT_EQUAL(TOUS_LES_CRISTAUX, partie.gagnes());
  // Le chef en vie, la grille est fermée (annoncé en arrivant seulement) et on n'entre pas
  Commande avance;
  avance.gaz = 1;
  partie.combatModifiable().paix(l.x, l.y, 60);  // le chef et les gardiens ne viennent pas gêner
  partie.placer(l.x, l.y + 14, 0);
  int fermees = 0;
  for (int k = 0; k < 40; k++) {
    partie.actualiser(DT, avance);
    fermees += (partie.evenements() & EVT_GROTTE_FERMEE) != 0;
  }
  TEST_ASSERT_EQUAL(1, fermees);
  TEST_ASSERT_TRUE(partie.etat() == Etat::COURSE && !partie.grotteOuverte());
  TEST_ASSERT_TRUE(partie.tank().y > l.y);
  // Le chef détruit, elle s'ouvre : on entre
  partie.combatModifiable().retirerGardiens();
  for (int k = 0; k < 60 && partie.etat() == Etat::COURSE; k++) partie.actualiser(DT, avance);
  TEST_ASSERT_TRUE(partie.etat() == Etat::GAGNEE && partie.volcanEteint());
  TEST_ASSERT_TRUE(partie.evenements() & EVT_VOLCAN);
  for (int k = 0; k < 500; k++) partie.actualiser(DT, c);
  TEST_ASSERT_EQUAL(0, partie.lave().nbBrulantes());
}

// Le chef encaisse VIES_CHEF obus, la lave ne le brûle pas, une mine lui enlève 3 vies ; il tire en éventail
void test_chef() {
  static Combat combat;
  static Lave lave;
  static Decor decor;
  monde.initialiser(7919);
  const pixelroad::Depart d = monde.depart();
  decor.commencer(monde, d.x, d.y);
  lave.commencer(1, d.x, d.y);
  pixelroad::Voiture j;
  j.x = d.x;
  j.y = d.y;
  combat.commencer(1);
  combat.ajouterChef(d.x + 30, d.y, d.x + 31, d.y);
  TEST_ASSERT_EQUAL(1, combat.nbGardiens());
  TEST_ASSERT_EQUAL(VIES_CHEF, combat.ennemi(0).vies);
  lave.poser(Lave::caseDe(d.x + 30), Lave::caseDe(d.y), Lave::BRULANTE);
  combat.actualiser(DT, monde, decor, lave, j, 5, 0, 0, true);
  TEST_ASSERT_EQUAL(VIES_CHEF, combat.ennemi(0).vies);
  TEST_ASSERT_TRUE(combat.miner(d.x, d.y));  // une mine ennemie ne le touche pas
  bool mort = false;
  int tirs = 0;
  j.angle = 1.5707963f;  // vers le chef
  for (int k = 0; k < 3000 && !mort; k++) {
    j.x = combat.ennemi(0).tank.x - 22;
    j.y = combat.ennemi(0).tank.y;
    tirs += combat.tirer(j);
    combat.actualiser(DT, monde, decor, lave, j, 5, 0, 0, true);
    mort = combat.evenements() & EVT_CHEF;
  }
  TEST_ASSERT_TRUE(mort);
  TEST_ASSERT_GREATER_OR_EQUAL(VIES_CHEF, tirs);
  TEST_ASSERT_EQUAL(0, combat.nbGardiens());
}

// ---------- Ennemis variés ----------
namespace {
Combat varie;
Lave laveVide;
Decor decorVarie;
pixelroad::Voiture joueurVarie;
// Un terrain dégagé (monde 7919), le joueur au départ, tourné vers la droite
void preparerVarie() {
  float x, y;
  TEST_ASSERT_TRUE(placeDegagee(x, y));
  laveVide.commencer(1, x, y);
  decorVarie.commencer(monde, x, y);
  joueurVarie = pixelroad::Voiture();
  joueurVarie.x = x;
  joueurVarie.y = y;
  joueurVarie.angle = 1.5707963f;
  varie.commencer(1);
}
uint16_t avancerVarie(float s, bool intouchable = false) {
  uint16_t evt = 0;
  for (float t = 0; t < s; t += DT) {
    varie.actualiser(DT, monde, decorVarie, laveVide, joueurVarie, 5, 0, 0, intouchable);
    evt |= varie.evenements();
  }
  return evt;
}
}  // namespace

// L'avant du blindé arrête les obus ; par derrière il en faut deux, une mine le détruit même de face
void test_blinde() {
  preparerVarie();
  varie.ajouterEnnemi(joueurVarie.x + 40, joueurVarie.y, -1.5707963f, Genre::BLINDE);  // face au joueur
  TEST_ASSERT_TRUE(varie.tirer(joueurVarie));
  uint16_t evt = avancerVarie(0.5f, true);
  TEST_ASSERT_TRUE(evt & EVT_RICOCHET);
  TEST_ASSERT_FALSE(evt & EVT_TOUCHE);
  TEST_ASSERT_EQUAL(2, varie.ennemi(0).vies);
  preparerVarie();
  static Butin butin;
  Tas tas[8];
  butin.commencer(monde, 1e5f, 1e5f, nullptr, 0);
  varie.recolter(&butin);
  varie.ajouterEnnemi(joueurVarie.x + 30, joueurVarie.y, 1.5707963f, Genre::BLINDE);  // de dos
  for (int n = 0; n < 2; n++) {
    TEST_ASSERT_TRUE(varie.tirer(joueurVarie));
    evt = avancerVarie(0.6f, true);
    TEST_ASSERT_FALSE(evt & EVT_RICOCHET);
  }
  TEST_ASSERT_TRUE(evt & EVT_DETRUIT);
  TEST_ASSERT_EQUAL(2, butin.proches(joueurVarie.x + 30, joueurVarie.y, 30, tas, 8));
  // On peut le contourner : il tourne moins vite que le joueur autour de lui
  preparerVarie();
  varie.ajouterEnnemi(joueurVarie.x + 36, joueurVarie.y, -1.5707963f, Genre::BLINDE);
  const float ex = joueurVarie.x + 36, ey = joueurVarie.y;
  float a = -1.5707963f;
  for (float t = 0; t < 3; t += DT) {
    a += 45.0f / 36 * DT;
    joueurVarie.x = ex + 36 * sinf(a);
    joueurVarie.y = ey - 36 * cosf(a);
    avancerVarie(DT, true);
  }
  const pixelroad::Voiture& b = varie.ennemi(0).tank;
  TEST_ASSERT_GREATER_THAN(50, (int)(57.3f * fabsf(remainderf(atan2f(joueurVarie.x - b.x, b.y - joueurVarie.y) - b.angle, 6.2831853f))));
}

// Champ de force : deux obus absorbés même de dos, puis un blindé ordinaire ; une mine le fait seulement éclater. À
// l'arrivée, environ un blindé sur deux en a un
void test_champ_de_force() {
  preparerVarie();
  varie.ajouterEnnemi(joueurVarie.x + 30, joueurVarie.y, 1.5707963f, Genre::BLINDE);  // de dos
  varie.proteger(0);
  for (int n = 0; n < 2; n++) {
    TEST_ASSERT_TRUE(varie.tirer(joueurVarie));
    const uint16_t evt = avancerVarie(0.6f, true);
    TEST_ASSERT_TRUE(evt & (n ? EVT_TOUCHE : EVT_RICOCHET));
    TEST_ASSERT_EQUAL(1 - n, varie.ennemi(0).champ);
    TEST_ASSERT_EQUAL(VIES_ENNEMI, varie.ennemi(0).vies);
  }
  TEST_ASSERT_TRUE(varie.tirer(joueurVarie));
  avancerVarie(0.6f, true);
  TEST_ASSERT_EQUAL(VIES_ENNEMI - 1, varie.ennemi(0).vies);
  preparerVarie();
  varie.donnerMega();
  varie.ajouterEnnemi(joueurVarie.x + 40, joueurVarie.y, -1.5707963f, Genre::BLINDE);
  varie.proteger(0);
  TEST_ASSERT_TRUE(varie.tirer(joueurVarie));
  avancerVarie(0.8f, true);
  TEST_ASSERT_TRUE(varie.ennemi(0).actif && varie.ennemi(0).champ == 0 && varie.ennemi(0).vies == VIES_ENNEMI);
  int blindes = 0, champs = 0;
  for (int g = 0; g < 6000; g++) {
    varie.commencer(g + 1);
    varie.varier(2);
    for (int k = 0; k < 10; k++) varie.actualiser(DT, monde, decorVarie, laveVide, joueurVarie, 5, 3, 0, true);
    for (int n = 0; n < MAX_ENNEMIS; n++) {
      if (!varie.ennemi(n).actif) continue;
      blindes += varie.ennemi(n).genre == Genre::BLINDE;
      champs += varie.ennemi(n).champ > 0;
    }
  }
  for (int g = 0; g < 200; g++) {  // embuscade : des tanks ordinaires, jamais de bulle
    varie.commencer(g + 1);
    varie.varier(2);
    varie.embuscade();
    for (int k = 0; k < 10; k++) varie.actualiser(DT, monde, decorVarie, laveVide, joueurVarie, 5, 0, 0, true);
    for (int n = 0; n < MAX_ENNEMIS; n++) TEST_ASSERT_FALSE(varie.ennemi(n).actif && varie.ennemi(n).champ > 0);
  }
  printf("  champ de force : %d blindes sur %d\n", champs, blindes);
  TEST_ASSERT_TRUE(champs * 100 > blindes * 40 && champs * 100 < blindes * 60);
}

// Gros tank (5 cristaux) : trois obus à la fois ; VIES_GROS obus pour le détruire, une mine ne suffit pas
void test_gros_tank() {
  preparerVarie();
  varie.ajouterEnnemi(joueurVarie.x + 40, joueurVarie.y, -1.5707963f, Genre::GROS);
  int tirs = 0;
  for (float t = 0; t < 8 && !tirs; t += DT) {
    varie.actualiser(DT, monde, decorVarie, laveVide, joueurVarie, 5, 0, 0, true);
    tirs = varie.tirsEnnemis();
  }
  TEST_ASSERT_EQUAL(3, tirs);
  preparerVarie();
  varie.ajouterEnnemi(joueurVarie.x + 40, joueurVarie.y, -1.5707963f, Genre::GROS);
  TEST_ASSERT_EQUAL(VIES_GROS, varie.ennemi(0).vies);
  varie.donnerMega();
  TEST_ASSERT_TRUE(varie.tirer(joueurVarie));
  avancerVarie(0.8f, true);
  TEST_ASSERT_TRUE(varie.ennemi(0).actif && varie.ennemi(0).vies == VIES_GROS - 3);
}

// Il fonce et explose au contact : un coup pour le joueur, et l'ennemi d'à côté est détruit ; détruit de loin, rien
void test_kamikaze() {
  preparerVarie();
  varie.ajouterEnnemi(joueurVarie.x + 45, joueurVarie.y, -1.5707963f, Genre::KAMIKAZE);
  uint16_t evt = avancerVarie(3);
  TEST_ASSERT_TRUE(evt & EVT_COUP);
  TEST_ASSERT_FALSE(evt & EVT_TIR_ENNEMI);
  TEST_ASSERT_EQUAL(0, varie.nbEnnemis());
  preparerVarie();
  varie.ajouterEnnemi(joueurVarie.x + 40, joueurVarie.y, -1.5707963f, Genre::KAMIKAZE);
  varie.ajouterEnnemi(joueurVarie.x + 50, joueurVarie.y, 1.5707963f);
  TEST_ASSERT_TRUE(varie.tirer(joueurVarie));
  evt = avancerVarie(0.4f);
  TEST_ASSERT_FALSE(evt & EVT_COUP);
  TEST_ASSERT_EQUAL(2, varie.detruits());
}

// Le trait annonce le tir : immobile, le joueur est touché ; s'il bouge pendant que le trait est figé, non
void test_tireur() {
  for (int bouge = 0; bouge < 2; bouge++) {
    preparerVarie();
    varie.ajouterEnnemi(joueurVarie.x + 50, joueurVarie.y, -1.5707963f, Genre::TIREUR);
    float trait = 0;
    uint16_t evt = 0;
    for (float t = 0; t < 8 && !(evt & EVT_TIR_ENNEMI); t += DT) {
      evt |= avancerVarie(DT / 2);
      const float visee = varie.ennemi(0).visee;
      trait += visee > 0 ? DT : 0;
      if (bouge && visee > 0 && visee < VISEE_FIGEE_S) joueurVarie.y += 45 * DT;
    }
    TEST_ASSERT_TRUE(evt & EVT_TIR_ENNEMI);
    TEST_ASSERT_FLOAT_WITHIN(0.1f, VISEE_S, trait);
    evt = avancerVarie(0.6f);
    TEST_ASSERT_EQUAL(!bouge, (evt & EVT_COUP) != 0);
  }
}

// Il tourne autour du joueur sans s'arrêter ni le percuter, et tire
void test_eclaireur() {
  preparerVarie();
  varie.ajouterEnnemi(joueurVarie.x + 40, joueurVarie.y, 0, Genre::ECLAIREUR);
  float tour = 0, avant = 1.5707963f;
  uint16_t evt = 0;
  for (float t = 0; t < 12; t += DT) {
    evt |= avancerVarie(DT / 2, true);
    const pixelroad::Voiture& e = varie.ennemi(0).tank;
    const float a = atan2f(e.x - joueurVarie.x, joueurVarie.y - e.y);
    tour += fabsf(remainderf(a - avant, 6.2831853f));
    avant = a;
    TEST_ASSERT_TRUE(hypotf(e.x - joueurVarie.x, e.y - joueurVarie.y) > 12);
  }
  TEST_ASSERT_TRUE(evt & EVT_TIR_ENNEMI);
  TEST_ASSERT_GREATER_THAN(3, (int)tour);  // rad
}

// Aucun nouveau genre sans cristal, un de plus à chaque cristal, un seul de chaque à la fois
void test_genres_selon_les_cristaux() {
  for (int niveau = 0; niveau <= 6; niveau++) {
    int vus = 0;
    preparerVarie();
    for (int g = 0; g < 80; g++) {  // 80 débuts de partie : la première arrivée ; un sur dix continue 20 s
      varie.commencer(g + 1);
      varie.varier(niveau);
      for (int k = 0; k < (g % 10 ? 10 : 1000); k++) {
        varie.actualiser(DT, monde, decorVarie, laveVide, joueurVarie, 5, 3, 0, true);
        int nb[NB_GENRES] = {};
        for (int n = 0; n < MAX_ENNEMIS; n++)
          if (varie.ennemi(n).actif) {
            vus |= 1 << (int)varie.ennemi(n).genre;
            nb[(int)varie.ennemi(n).genre]++;
          }
        for (int genre = 1; genre < NB_GENRES; genre++) TEST_ASSERT_LESS_OR_EQUAL(1, nb[genre]);
      }
    }
    const int attendus = niveau < NB_GENRES ? niveau + 1 : NB_GENRES;
    TEST_ASSERT_EQUAL((1 << attendus) - 1, vus);
  }
}

// Gardiens variés : gris sans cristal, un puis deux par lieu, d'un genre déjà rencontré ; les mêmes quand on revient. Sur
// l'île, un kamikaze (il vient exploser sur le joueur) et un tireur
void test_gardiens_varies() {
  static Lieu lieux[NB_CRISTAUX];
  for (uint32_t g = 1;; g++) {
    monde.initialiser(g * 7919, false, true);
    placerBase(monde, base);
    recherche.commencer(monde, base.dx, base.dy);
    if (recherche.terminer()) break;
  }
  memcpy(lieux, recherche.lieux(), sizeof(lieux));
  auto varies = [](int* nb) {
    int vus = 0;
    *nb = 0;
    for (int e = 0; e < MAX_ENNEMIS; e++) {
      const Ennemi& n = partie.combat().ennemi(e);
      if (!n.actif || !n.gardien || n.genre == Genre::TANK) continue;
      vus |= 1 << (int)n.genre;
      ++*nb;
    }
    return vus;
  };
  int tous = 0, nb = 0;
  for (int niveau = 0; niveau < NB_CRISTAUX; niveau++) {
    const uint8_t gagnes = (uint8_t)((1 << niveau) - 1);
    partie.commencer(monde, 3, lieux, NB_CRISTAUX, gagnes, base);
    int avant[NB_CRISTAUX] = {};
    for (int tour = 0; tour < 2; tour++)
      for (int k = 0; k < NB_CRISTAUX; k++) {
        if (gagnes >> (int)lieux[k].region & 1) continue;
        partie.placer(lieux[k].x + 170, lieux[k].y, 0);
        partie.actualiser(DT, Commande());
        Commande c;
        c.volant = 0.2f;
        for (int n = 0; n < 30; n++) partie.actualiser(DT, c);
        TEST_ASSERT_EQUAL(k, partie.lieuActif());
        TEST_ASSERT_EQUAL(gardiensPour(gagnes), partie.combat().nbGardiens());
        const int vus = varies(&nb);
        TEST_ASSERT_EQUAL(niveau < 2 ? niveau : 2, nb);
        TEST_ASSERT_LESS_THAN(1 << (niveau + 1), vus);  // jamais un genre pas encore gagné
        if (tour) TEST_ASSERT_EQUAL(avant[k], vus);
        avant[k] = vus;
        tous |= vus;
      }
  }
  TEST_ASSERT_EQUAL(0x1E, tous);

  static RechercheLieu volcan;
  volcan.commencer(monde, base.dx, base.dy, TOUTES_LES_REGIONS, DISTANCE_VOLCAN, lieux, NB_CRISTAUX, false);
  while (!volcan.premier() && volcan.avancer()) {
  }
  TEST_ASSERT_NOT_NULL(volcan.premier());
  const Lieu ile = *volcan.premier();
  partie.commencer(monde, 3, lieux, NB_CRISTAUX, TOUS_LES_CRISTAUX, base);
  partie.viserVolcan(ile);
  TEST_ASSERT_EQUAL(1 << (int)Genre::KAMIKAZE | 1 << (int)Genre::TIREUR, varies(&nb));
  Point k{};
  for (int e = 0; e < MAX_ENNEMIS; e++)
    if (partie.combat().ennemi(e).actif && partie.combat().ennemi(e).genre == Genre::KAMIKAZE)
      k = {partie.combat().ennemi(e).tank.x, partie.combat().ennemi(e).tank.y};
  partie.placer(ile.x + (k.x < ile.x ? -14 : 14), ile.y + 46, 0);
  Commande c;
  c.volant = 0.2f;
  bool explose = false;
  for (int n = 0; n < 600 && !explose && enCours(); n++) {
    partie.actualiser(DT, c);
    explose = !(varies(&nb) >> (int)Genre::KAMIKAZE & 1);
  }
  TEST_ASSERT_TRUE(explose);
}

// Le cratère : fermé, place du boss dégagée, tout le reste atteignable sans toucher la lave ; on y perd et on y revient
void test_cratere() {
  static uint16_t pixels[COTE_CRATERE * COTE_CRATERE];
  static Cratere cratere;
  cratere.commencer(pixels);
  while (cratere.peindre()) {
  }
  TEST_ASSERT_TRUE(cratere.pret());
  monde.initialiser(7919, false, true);
  placerBase(monde, base);
  partie.commencer(monde, 3, nullptr, 0, TOUS_LES_CRISTAUX, base);
  partie.entrerCratere(cratere);
  const Lave& lave = partie.lave();
  // Mêmes cases de lave que la carte, sous tout l'écran ; aucune sous un rocher
  int brulantes = 0;
  for (int j = 0; j < CASES_CRATERE; j++)
    for (int i = 0; i < CASES_CRATERE; i++) {
      TEST_ASSERT_EQUAL(cratere.lave(i, j), lave.etat(i, j) == Lave::BRULANTE);
      brulantes += cratere.lave(i, j);
      if (!cratere.lave(i, j)) continue;
      const float x = i * 8 + 4, y = j * 8 + 4;
      TEST_ASSERT_TRUE(hypotf(x - CENTRE_CRATERE, y - CENTRE_CRATERE) > PLACE_BOSS);
      for (int k = 0; k < Cratere::NB_ROCHERS; k++)
        TEST_ASSERT_TRUE(hypotf(x - cratere.rocher(k).x, y - cratere.rocher(k).y) > cratere.rocher(k).r + 4);
    }
  TEST_ASSERT_GREATER_THAN(100, brulantes);
  for (float a = 0; a < 6.28f; a += 0.02f) {
    TEST_ASSERT_TRUE(cratere.dur(CENTRE_CRATERE + 184 * cosf(a), CENTRE_CRATERE + 184 * sinf(a)));  // parois
    for (float d = 0; d < PLACE_BOSS; d += 5)
      TEST_ASSERT_TRUE(cratere.libre(CENTRE_CRATERE + d * cosf(a), CENTRE_CRATERE + d * sinf(a), RAYON_TANK));
  }
  // Remplissage depuis l'entrée, tous les 4 px, à 2 px au moins de la lave
  constexpr int M = COTE_CRATERE / 4;
  static bool libre[M][M], atteint[M][M];
  static int file[M * M];
  int nbLibres = 0, fin = 0, n = 0;
  for (int b = 0; b < M; b++)
    for (int a = 0; a < M; a++) {
      const float x = a * 4 + 2, y = b * 4 + 2;
      const float d = lave.distance(x, y, Lave::BRULANTE, 1);
      libre[b][a] = cratere.libre(x, y, RAYON_TANK) && (d < 0 || d > 2);
      atteint[b][a] = false;
      nbLibres += libre[b][a];
    }
  file[fin++] = (int)(ENTREE_CRATERE_Y / 4) * M + (int)(ENTREE_CRATERE_X / 4);
  TEST_ASSERT_TRUE(libre[file[0] / M][file[0] % M]);
  atteint[file[0] / M][file[0] % M] = true;
  for (; n < fin; n++)
    for (int k = 0; k < 4; k++) {
      const int a = file[n] % M + (k == 0) - (k == 1), b = file[n] / M + (k == 2) - (k == 3);
      if (a < 0 || b < 0 || a >= M || b >= M || !libre[b][a] || atteint[b][a]) continue;
      atteint[b][a] = true;
      file[fin++] = b * M + a;
    }
  TEST_ASSERT_TRUE(atteint[M / 2][M / 2]);
  printf("  cratere : %d cases de lave, %d %% de la place atteinte\n", brulantes, fin * 100 / nbLibres);
  TEST_ASSERT_GREATER_THAN(97, fin * 100 / nbLibres);
  // Un tour complet entre la rivière et les parois, à 4 px au moins de la lave : de part et d'autre de l'entrée, sans la franchir
  auto dehors = [&](int a, int b) {
    const float x = a * 4 + 2, y = b * 4 + 2, d = lave.distance(x, y, Lave::BRULANTE, 1);
    return hypotf(x - CENTRE_CRATERE, y - CENTRE_CRATERE) > 122 && cratere.libre(x, y, RAYON_TANK) && (d < 0 || d >= 4);
  };
  memset(atteint, 0, sizeof(atteint));
  fin = 0;
  const int rang = (int)(ENTREE_CRATERE_Y / 4);
  file[fin++] = rang * M + M / 2;
  atteint[rang][M / 2] = true;
  for (n = 0; n < fin; n++)
    for (int k = 0; k < 4; k++) {
      const int a0 = file[n] % M, a = a0 + (k == 0) - (k == 1), b = file[n] / M + (k == 2) - (k == 3);
      if (a < 0 || b < 0 || a >= M || b >= M || atteint[b][a] || !dehors(a, b)) continue;
      if (b > M / 2 && (a0 < M / 2) != (a < M / 2)) continue;  // la ligne de départ
      atteint[b][a] = true;
      file[fin++] = b * M + a;
    }
  TEST_ASSERT_TRUE(atteint[rang][M / 2 - 1]);
  // Tout droit : le passage, le centre, sans brûler ni ennemi ; des caisses quand il manque des obus
  const int pleines = partie.vies();
  Commande c;
  c.gaz = 1;
  bool caisse = false;
  for (int k = 0; k < 150; k++) {
    partie.tirer();
    partie.actualiser(DT, c);
  }
  TEST_ASSERT_TRUE(partie.tank().y < ENTREE_CRATERE_Y - 100);
  TEST_ASSERT_EQUAL(pleines, partie.vies());
  c.gaz = 0;
  for (int k = 0; k < 600; k++) {
    partie.actualiser(DT, c);
    float x, y;
    for (int q = 0; q < PLACES_CAISSES; q++) caisse |= partie.combat().caisse(q, x, y);
    TEST_ASSERT_EQUAL(0, partie.combat().nbEnnemis());
  }
  TEST_ASSERT_TRUE(caisse);
  // Dans la rivière jusqu'à la dernière vie, puis de nouveau à l'entrée, en pleine forme
  for (int k = 0; k < 3000 && partie.etat() == Etat::COURSE; k++) {
    partie.placer(CENTRE_CRATERE, CENTRE_CRATERE - 119, 0);
    partie.actualiser(DT, c);
  }
  TEST_ASSERT_TRUE(partie.etat() == Etat::FINI);
  partie.repartir();
  TEST_ASSERT_TRUE(partie.auCratere() && partie.etat() == Etat::COURSE);
  TEST_ASSERT_EQUAL(pleines, partie.vies());
  TEST_ASSERT_TRUE(partie.tank().x == ENTREE_CRATERE_X && partie.tank().y == ENTREE_CRATERE_Y);
  partie.commencer(monde, 3, nullptr, 0, 0, base);  // retour au monde
  TEST_ASSERT_FALSE(partie.auCratere());
}

// Le boss : il sort, roule vers le joueur sans jamais le recouvrir, écrase des rochers ; quatre zones dans l'ordre, une
// seule vulnérable à la fois ; sans chenilles, il ne roule plus ; un coffre par zone ; le recommencer le remet à neuf
void test_boss() {
  static uint16_t pixels[COTE_CRATERE * COTE_CRATERE];
  static Cratere cratere;
  cratere.commencer(pixels);
  while (cratere.peindre()) {
  }
  static uint16_t avant[COTE_CRATERE * COTE_CRATERE];
  memcpy(avant, pixels, sizeof(avant));
  partie.commencer(monde, 3, nullptr, 0, TOUS_LES_CRISTAUX, base);
  partie.entrerCratere(cratere);
  const Boss& boss = partie.boss();
  Boss& b = partie.bossModifiable();
  Commande c;
  auto passer = [&](float s) {
    int evt = 0;
    for (float t = 0; t < s; t += DT) {
      partie.actualiser(DT, c);
      evt |= boss.evenements();
      if (boss.actif() && boss.zone() != ZoneBoss::DETRUIT) TEST_ASSERT_FALSE(boss.contact(partie.tank().x, partie.tank().y, RAYON_TANK));
    }
    return evt;
  };
  auto point = [&](float a, float v, float& x, float& y) {  // sur la coque : de côté, vers l'avant
    x = boss.x() + a * cosf(boss.angle()) + v * sinf(boss.angle());
    y = boss.y() + a * sinf(boss.angle()) - v * cosf(boss.angle());
  };
  auto frapper = [&](float a, float v) {
    float x, y;
    point(a, v, x, y);
    return b.toucher(x, y);
  };
  TEST_ASSERT_TRUE(frapper(-40, 0) != Impact::TOUCHE);  // pas pendant qu'il sort
  TEST_ASSERT_TRUE(passer(SORTIE_BOSS_S + 0.5f) & BOSS_SORTI);
  partie.placer(CENTRE_CRATERE, CENTRE_CRATERE + 95, 0);
  auto rouler = [&](float s) {  // le boss seul : le joueur ne prend pas de coups
    for (float t = 0; t < s; t += DT) {
      b.actualiser(DT, cratere, partie.tank().x, partie.tank().y);
      TEST_ASSERT_FALSE(boss.contact(partie.tank().x, partie.tank().y, RAYON_TANK));
    }
  };
  rouler(25);  // le joueur ne bouge pas : il arrive contre lui
  TEST_ASSERT_TRUE(boss.heurte(partie.tank().x, partie.tank().y));
  // Touché : un cœur, repoussé, protégé un moment ; puis il revient et recommence
  const int avantCoup = partie.vies();
  const float loin = hypotf(partie.tank().x - boss.x(), partie.tank().y - boss.y());
  partie.actualiser(DT, c);
  TEST_ASSERT_TRUE(partie.heurteParBoss());
  TEST_ASSERT_EQUAL(avantCoup - 1, partie.vies());
  passer(0.3f);
  TEST_ASSERT_TRUE(hypotf(partie.tank().x - boss.x(), partie.tank().y - boss.y()) > loin + 8);
  passer(INTOUCHABLE_S - 0.4f);
  TEST_ASSERT_EQUAL(avantCoup - 1, partie.vies());
  passer(3);
  TEST_ASSERT_EQUAL(avantCoup - 2, partie.vies());
  // De tous les côtés : jamais poussé dans la lave
  for (int k = 0; k < 24; k++) {
    partie.entrerCratere(cratere);
    passer(SORTIE_BOSS_S + 0.2f);
    float x, y;
    bool pose = false;
    for (float r = 40; r < 70 && !pose; r += 0.5f) {
      x = boss.x() + r * cosf(k * 0.2618f);
      y = boss.y() + r * sinf(k * 0.2618f);
      pose = partie.libre(x, y);
    }
    partie.placer(x, y, 0);
    const int vies = partie.vies();
    partie.actualiser(DT, c);
    TEST_ASSERT_EQUAL(vies - 1, partie.vies());
    passer(0.3f);
    TEST_ASSERT_EQUAL(vies - 1, partie.vies());
    TEST_ASSERT_FALSE(partie.lave().brule(partie.tank().x, partie.tank().y));
  }
  for (int k = 0; k < 8; k++) {  // autour du cratère : il suit, dans son cercle
    partie.placer(CENTRE_CRATERE + 158 * cosf(k * 0.785f), CENTRE_CRATERE + 158 * sinf(k * 0.785f), 0);
    if (!partie.libre(partie.tank().x, partie.tank().y)) continue;
    rouler(8);
    TEST_ASSERT_TRUE(hypotf(boss.x() - CENTRE_CRATERE, boss.y() - CENTRE_CRATERE) <= BOSS_LOIN + 0.1f);
  }
  int ecrases = 0;
  for (int k = 0; k < Cratere::NB_ROCHERS; k++) ecrases += !cratere.rocher(k).debout;
  TEST_ASSERT_GREATER_THAN(0, ecrases);
  // Au bord, il reste de la place pour le tank entre lui et la paroi
  TEST_ASSERT_TRUE(BOSS_LOIN + hypotf(BOSS_DEMI_L, BOSS_DEMI_V) + 2 * RAYON_TANK < RAYON_CRATERE - 8);
  // Un vrai obus du joueur, de côté, sur une chenille ; puis une mine
  float x, y;
  partie.placer(ENTREE_CRATERE_X, ENTREE_CRATERE_Y, 0);
  b.commencer();
  passer(SORTIE_BOSS_S + 0.2f);
  while (partie.etat() != Etat::COURSE) partie.repartir();
  point(-60, 0, x, y);
  partie.placer(x, y, boss.angle() + 1.5707963f);
  TEST_ASSERT_TRUE(partie.tirer());
  for (int k = 0; k < 20; k++) partie.actualiser(DT, c);
  TEST_ASSERT_EQUAL(VIES_BOSS[0] - 1, boss.vies(0));
  // Dans l'ordre, le tank hors de portée
  partie.placer(ENTREE_CRATERE_X, ENTREE_CRATERE_Y, 0);
  TEST_ASSERT_TRUE(frapper(0, -2) == Impact::RICOCHET);
  TEST_ASSERT_TRUE(frapper(27, 12) == Impact::RICOCHET);
  const float places[Boss::NB_PARTIES][2] = {{-40, 0}, {40, 0}, {-27, 12}, {27, 12}, {0, -2}, {0, -2}};
  int coups = 1;
  for (int k = 0; k < Boss::NB_PARTIES; k++) {
    const ZoneBoss zone = boss.zone();
    while (boss.vies(k) > 0) {
      const Impact i = frapper(places[k][0], places[k][1]);
      TEST_ASSERT_TRUE(i == Impact::TOUCHE);
      coups++;
    }
    if (boss.zone() == zone) continue;
    TEST_ASSERT_TRUE(frapper(0, -2) != Impact::TOUCHE);  // un répit
    TEST_ASSERT_TRUE(passer(REPIT_BOSS_S + 0.1f) & BOSS_ZONE);
    const int n = (int)zone;
    if (n < Partie::COFFRE_BOUCLIER) {
      const auto& coffre = partie.coffreBoss(n);
      TEST_ASSERT_TRUE(coffre.pose && !coffre.pris && !partie.lave().brule(coffre.x, coffre.y));
    }
  }
  TEST_ASSERT_EQUAL(2 * VIES_BOSS[0] + 2 * VIES_BOSS[1] + VIES_BOSS[2] + VIES_BOSS[3], coups);
  const int avantChute = partie.vies();
  partie.encaisser();
  TEST_ASSERT_EQUAL(avantChute, partie.vies());  // il explose : c'est gagné, plus de dégâts
  TEST_ASSERT_TRUE(passer(CHUTE_BOSS_S) & BOSS_VAINCU);
  TEST_ASSERT_FALSE(boss.actif());
  // Les coffres : bouclier et munitions
  partie.encaisser();
  const int vies = partie.vies();
  partie.tirer();
  partie.placer(partie.coffreBoss(0).x, partie.coffreBoss(0).y, 0);
  partie.actualiser(DT, c);
  TEST_ASSERT_EQUAL(1, partie.coffrePris());
  TEST_ASSERT_TRUE(partie.bouclier() && partie.vies() == vies + 1 && !partie.combat().manque());
  // Sans chenilles il tourne sur place ; explosion : trois coups ; le cœur se referme
  partie.entrerCratere(cratere);
  TEST_ASSERT_EQUAL_MEMORY(avant, pixels, sizeof(avant));  // les rochers sont revenus, le sol est comme neuf
  passer(SORTIE_BOSS_S + 0.2f);
  point(-50, 0, x, y);
  TEST_ASSERT_TRUE(b.exploser(x, y, RAYON_MEGA));
  TEST_ASSERT_EQUAL(VIES_BOSS[0] - COUPS_EXPLOSION, boss.vies(0));
  while (boss.zone() == ZoneBoss::CHENILLES) b.exploser(boss.x(), boss.y(), 1e9f);
  const float bx = boss.x(), by = boss.y(), angle = boss.angle();
  partie.placer(CENTRE_CRATERE, CENTRE_CRATERE - 150, 0);
  passer(5);
  TEST_ASSERT_TRUE(boss.x() == bx && boss.y() == by && boss.angle() != angle);
  for (int k = 0; k < 40 && boss.zone() != ZoneBoss::COEUR; k++) {
    b.exploser(boss.x(), boss.y(), 1e9f);
    passer(1.1f);
  }
  int ouvert = 0, ferme = 0;
  for (int k = 0; k < 700; k++) {
    partie.actualiser(DT, c);
    boss.coeurOuvert() ? ouvert++ : ferme++;
    if (!boss.coeurOuvert()) TEST_ASSERT_TRUE(frapper(0, -2) == Impact::RICOCHET);
  }
  TEST_ASSERT_TRUE(ouvert > ferme && ferme > 150);
}

// Un coffre au bouclier de temps en temps, un seul à la fois, seulement pendant les chenilles et sans bouclier
void test_coffre_bouclier() {
  static uint16_t pixels[COTE_CRATERE * COTE_CRATERE];
  static Cratere cratere;
  cratere.commencer(pixels);
  while (cratere.peindre()) {
  }
  partie.commencer(monde, 3, nullptr, 0, TOUS_LES_CRISTAUX, base);
  partie.entrerCratere(cratere);
  const auto& coffre = partie.coffreBoss(Partie::COFFRE_BOUCLIER);
  Commande c;
  auto jouer = [&](float s) {
    for (float t = 0; t < s; t += DT) partie.actualiser(DT, c);
  };
  jouer(PREMIER_BOUCLIER_S - 0.5f);
  TEST_ASSERT_FALSE(coffre.pose);
  jouer(1);
  TEST_ASSERT_TRUE(coffre.pose && !coffre.pris);
  TEST_ASSERT_TRUE(partie.libre(coffre.x, coffre.y) && !partie.lave().brule(coffre.x, coffre.y));
  TEST_ASSERT_TRUE(hypotf(coffre.x - partie.tank().x, coffre.y - partie.tank().y) > 40);
  const float x = partie.tank().x, y = partie.tank().y;
  const int vies = partie.vies();
  partie.placer(coffre.x, coffre.y, 0);
  partie.actualiser(DT, c);
  TEST_ASSERT_EQUAL(Partie::COFFRE_BOUCLIER + 1, partie.coffrePris());
  TEST_ASSERT_TRUE(partie.bouclier() && partie.vies() <= vies);
  partie.placer(x, y, 0);
  partie.encaisser();  // le bouclier est perdu : un autre plus tard
  TEST_ASSERT_FALSE(partie.bouclier());
  int attente = 0;
  while (coffre.pris && attente < 2000 && partie.etat() == Etat::COURSE) {
    for (int k = 0; k < 40 && attente % 100 == 0; k++) {  // reste dans son dos, loin de la lave
      const float a = partie.boss().angle() + 1.5707963f + (k % 2 ? k : -k) * 0.04f;
      const float px = CENTRE_CRATERE + 145 * cosf(a), py = CENTRE_CRATERE + 145 * sinf(a);
      if (!partie.libre(px, py) || partie.lave().distance(px, py, Lave::BRULANTE, 1) >= 0) continue;
      partie.placer(px, py, 0);
      break;
    }
    partie.actualiser(DT, c);
    attente++;
  }
  TEST_ASSERT_TRUE(coffre.pose && !coffre.pris);
  TEST_ASSERT_TRUE(attente * DT > ENTRE_BOUCLIERS_S - 1);
  // Les chenilles détruites : plus de nouveau
  partie.entrerCratere(cratere);
  jouer(SORTIE_BOSS_S + 0.2f);
  while (partie.boss().zone() == ZoneBoss::CHENILLES) partie.bossModifiable().exploser(partie.boss().x(), partie.boss().y(), 1e9f);
  jouer(PREMIER_BOUCLIER_S + 2);
  TEST_ASSERT_FALSE(coffre.pose);
}

// Les attaques du boss, une par zone : éventail devant lui, tirs visés annoncés, couronne et boules de feu, lave qui monte
void test_attaques_du_boss() {
  static uint16_t pixels[COTE_CRATERE * COTE_CRATERE];
  static Cratere cratere;
  cratere.commencer(pixels);
  while (cratere.peindre()) {
  }
  partie.commencer(monde, 3, nullptr, 0, TOUS_LES_CRISTAUX, base);
  partie.entrerCratere(cratere);
  static Boss b;
  float xj = CENTRE_CRATERE, yj = CENTRE_CRATERE + 100;
  b.commencer();
  int salves = 0;
  auto avancer = [&](float s, int obus) {  // chaque salve : obus tirs à la fois
    salves = 0;
    for (float t = 0; t < s; t += DT) {
      b.actualiser(DT, cratere, xj, yj);
      if (!b.nbTirs()) continue;
      salves++;
      TEST_ASSERT_EQUAL(obus, b.nbTirs());
    }
  };
  avancer(SORTIE_BOSS_S, 0);
  TEST_ASSERT_EQUAL(0, salves);
  avancer(12, 3);
  TEST_ASSERT_TRUE(salves == 2 || salves == 3);
  xj = b.x();  // dans son dos : il se retourne avant de tirer
  yj = b.y() - 70;
  avancer(2, 3);
  TEST_ASSERT_EQUAL(0, salves);
  // Canons : le trait suit le joueur, se fige, puis l'obus part exactement là ; l'un puis l'autre
  xj = CENTRE_CRATERE + 20;
  yj = CENTRE_CRATERE + 120;
  avancer(8, 3);
  while (b.zone() == ZoneBoss::CHENILLES) b.exploser(b.x(), b.y(), 1e9f);
  float x, y, angle, portee, dernierAngle = 0, xAvant = 0, yAvant = 0;
  bool figee, vuSuivre = false, vuFige = false;
  salves = 0;
  for (float t = 0; t < 12; t += DT) {
    xj += 10 * DT;
    b.actualiser(DT, cratere, xj, yj);
    if (b.nbTirs()) {
      TEST_ASSERT_EQUAL(1, b.nbTirs());
      TEST_ASSERT_TRUE(vuSuivre && vuFige);
      TEST_ASSERT_FLOAT_WITHIN(0.001f, dernierAngle, b.tir(0).angle);
      if (salves++) TEST_ASSERT_TRUE(hypotf(b.tir(0).x - xAvant, b.tir(0).y - yAvant) > 25);  // l'autre canon
      xAvant = b.tir(0).x;
      yAvant = b.tir(0).y;
      vuSuivre = vuFige = false;
    }
    if (!b.visee(x, y, angle, portee, figee)) continue;
    if (figee && vuFige) TEST_ASSERT_EQUAL_FLOAT(dernierAngle, angle);
    (figee ? vuFige : vuSuivre) = true;
    dernierAngle = angle;
  }
  TEST_ASSERT_TRUE(salves >= 4 && salves <= 6);
  while (b.zone() == ZoneBoss::CANONS) b.exploser(b.x(), b.y(), 1e9f);
  TEST_ASSERT_FALSE(b.visee(x, y, angle, portee, figee));
  avancer(12, OBUS_COURONNE);
  TEST_ASSERT_TRUE(salves >= 3 && b.bouleDeFeu());
  while (b.zone() == ZoneBoss::TOURELLE) b.exploser(b.x(), b.y(), 1e9f);
  avancer(REPIT_BOSS_S / 2, 0);
  TEST_ASSERT_TRUE(b.rayonLave() == LAVE_BORD && !b.bouleDeFeu());
  avancer(30, 0);
  TEST_ASSERT_EQUAL_FLOAT(LAVE_FIN, b.rayonLave());
  // Dans une vraie partie : boules de feu, puis lave annoncée avant de brûler, jamais sur les parois ni au centre
  Boss& vrai = partie.bossModifiable();
  Commande c;
  auto jouer = [&](float s) {
    for (float t = 0; t < s; t += DT) partie.actualiser(DT, c);
  };
  jouer(SORTIE_BOSS_S + 0.2f);
  auto finir = [&](ZoneBoss z) {
    while (vrai.zone() == z) vrai.exploser(vrai.x(), vrai.y(), 1e9f);
    jouer(REPIT_BOSS_S + 0.1f);
  };
  finir(ZoneBoss::CHENILLES);
  finir(ZoneBoss::CANONS);
  int boules = 0;
  for (int k = 0; k < 150; k++) {
    partie.actualiser(DT, c);
    partie.lave().jetsAnnonces([&](float, float, float) { boules++; });
  }
  TEST_ASSERT_GREATER_THAN(20, boules);
  finir(ZoneBoss::TOURELLE);
  partie.placer(CENTRE_CRATERE, vrai.y() > CENTRE_CRATERE ? CENTRE_CRATERE - 70 : CENTRE_CRATERE + 70, 0);
  static uint8_t avant[CASES_CRATERE][CASES_CRATERE];
  memset(avant, 0, sizeof(avant));
  const int brulait = partie.lave().nbBrulantes();
  for (float t = 0; t < 22; t += DT) {
    partie.actualiser(DT, c);
    for (int j = 0; j < CASES_CRATERE; j++)
      for (int i = 0; i < CASES_CRATERE; i++) {
        const uint8_t e = partie.lave().etat(i, j);
        if (t > 0 && e == Lave::BRULANTE) TEST_ASSERT_NOT_EQUAL(Lave::RIEN, avant[j][i]);
        avant[j][i] = e;
      }
  }
  TEST_ASSERT_GREATER_THAN(brulait + 300, partie.lave().nbBrulantes());
  int libres = 0;
  for (int j = 0; j < CASES_CRATERE; j++)
    for (int i = 0; i < CASES_CRATERE; i++) {
      const float cx = i * 8 + 4, cy = j * 8 + 4, d = hypotf(cx - CENTRE_CRATERE, cy - CENTRE_CRATERE);
      const bool brule = avant[j][i] == Lave::BRULANTE;
      if (d < 90) TEST_ASSERT_FALSE(brule);
      if (d > LAVE_FIN && !cratere.dur(cx, cy)) TEST_ASSERT_TRUE(brule);
      if (brule && !cratere.lave(i, j)) TEST_ASSERT_FALSE(cratere.dur(cx, cy));
      libres += d < 95 && partie.libre(cx, cy);
    }
  printf("  lave montee : %d cases libres au centre, a cote du boss\n", libres);
  TEST_ASSERT_GREATER_THAN(150, libres);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_lieu_du_cristal);
  RUN_TEST(test_forteresse);
  RUN_TEST(test_tours);
  RUN_TEST(test_renforts);
  RUN_TEST(test_ponts_larges);
  RUN_TEST(test_murs);
  RUN_TEST(test_gardiens);
  RUN_TEST(test_gardiens_varies);
  RUN_TEST(test_six_cristaux);
  RUN_TEST(test_aventure_complete);
  RUN_TEST(test_changement_de_lieu);
  RUN_TEST(test_ameliorations);
  RUN_TEST(test_neige_glisse);
  RUN_TEST(test_desert_jaillit);
  RUN_TEST(test_embuscade);
  RUN_TEST(test_police);
  RUN_TEST(test_buisson_ecrase);
  RUN_TEST(test_ponts_mines);
  RUN_TEST(test_jour_et_nuit);
  RUN_TEST(test_lieux_gardes);
  RUN_TEST(test_arbre_ecrase);
  RUN_TEST(test_ennemi_freine);
  RUN_TEST(test_grandes_regions);
  RUN_TEST(test_postes_places);
  RUN_TEST(test_poste_ferme);
  RUN_TEST(test_barriere_detruite);
  RUN_TEST(test_sentinelle_detruite);
  RUN_TEST(test_mission);
  RUN_TEST(test_base_en_paix);
  RUN_TEST(test_lave_eveillee);
  RUN_TEST(test_fenetre);
  RUN_TEST(test_depart_et_brulures);
  RUN_TEST(test_jamais_coince);
  RUN_TEST(test_dessin);
  RUN_TEST(test_tir_et_munitions);
  RUN_TEST(test_mine_du_joueur);
  RUN_TEST(test_ennemi_brule);
  RUN_TEST(test_ennemis);
  RUN_TEST(test_depannage);
  RUN_TEST(test_depannage_repete);
  RUN_TEST(test_arrivees_devant);
  RUN_TEST(test_caisses);
  RUN_TEST(test_voleur);
  RUN_TEST(test_mega_obus);
  RUN_TEST(test_rafale);
  RUN_TEST(test_depannage_lave_partout);
  RUN_TEST(test_chenilles_selon_le_sol);
  RUN_TEST(test_chenilles_traits);
  RUN_TEST(test_distance_lave);
  RUN_TEST(test_cactus_ecrase);
  RUN_TEST(test_cactus_ecrase_tuiles);
  RUN_TEST(test_noircir_pixel);
  RUN_TEST(test_caisse_seulement_si_manque);
  RUN_TEST(test_couleurs_de_jour);
  RUN_TEST(test_volcan);
  RUN_TEST(test_cratere);
  RUN_TEST(test_boss);
  RUN_TEST(test_attaques_du_boss);
  RUN_TEST(test_coffre_bouclier);
  RUN_TEST(test_chef);
  RUN_TEST(test_blinde);
  RUN_TEST(test_champ_de_force);
  RUN_TEST(test_gros_tank);
  RUN_TEST(test_kamikaze);
  RUN_TEST(test_tireur);
  RUN_TEST(test_eclaireur);
  RUN_TEST(test_genres_selon_les_cristaux);
  return UNITY_END();
}
