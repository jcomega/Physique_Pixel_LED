// Tests unitaires de lib/laverush (lave, tank, survie). Sur le Mac : pio test -e native
#include <unity.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>

#include "chenilles.h"
#include "dessin_lave.h"
#include "record.h"
#include "survie.h"
#include "tuiles.h"
#include <vector>

using namespace laverush;
using pixelroad::Commande;
using pixelroad::Monde;
using pixelroad::Sol;

void setUp() {}
void tearDown() {}

namespace {
Monde monde;
Survie survie;
constexpr float DT = 0.02f;
}  // namespace

// À l'écran, la lave n'est jamais posée sans annonce, ni tout près du tank ; l'eau seule l'arrête
void test_lave_annoncee() {
  static Lave lave, avant;
  monde.initialiser(7);
  lave.commencer(1, 0, 0);
  for (int k = 0; k < 3000; k++) {
    avant = lave;
    lave.actualiser(DT, monde, 0, 0, 0, 0, k * DT);
    for (int32_t j = -Lave::N / 2; j < Lave::N / 2; j++)
      for (int32_t i = -Lave::N / 2; i < Lave::N / 2; i++) {
        const Lave::Etat a = avant.etat(i, j), b = lave.etat(i, j);
        const float loin = fmaxf(fabsf((i + 0.5f) * 8), fabsf((j + 0.5f) * 8));
        if (b == Lave::BRULANTE && a != b && a != Lave::ANNONCEE) TEST_ASSERT_TRUE(loin > 64);
        if (a == Lave::BRULANTE) TEST_ASSERT_EQUAL(Lave::BRULANTE, b);
        if (b == Lave::EAU) TEST_ASSERT_TRUE(monde.sol((i + 0.5f) * 8, (j + 0.5f) * 8) == Sol::EAU);
        if (k < 60 && b >= Lave::ANNONCEE) TEST_ASSERT_TRUE(hypotf((i + 0.5f) * 8, (j + 0.5f) * 8) > FOYER_MIN - 8);
      }
  }
  TEST_ASSERT_GREATER_THAN(200, lave.nbBrulantes());
}

// La fenêtre suit le tank : la lave proche reste à sa place, celle qui sort est oubliée
void test_fenetre() {
  static Lave lave;
  monde.initialiser(7);
  lave.commencer(1, 0, 0);
  lave.poser(5, -3, Lave::BRULANTE);
  lave.poser(-30, 0, Lave::BRULANTE);
  for (float x = 0; x <= 100; x += 4) lave.actualiser(0, monde, x, 0, 0, 0, 0);
  TEST_ASSERT_TRUE(lave.brule(5 * 8 + 1, -3 * 8 + 1));
  TEST_ASSERT_EQUAL(Lave::RIEN, lave.etat(-30, 0));
  lave.actualiser(0, monde, 0, 0, 0, 0, 0);
  TEST_ASSERT_EQUAL(Lave::RIEN, lave.etat(-30, 0));  // oubliée, même en revenant
  lave.actualiser(0, monde, 50000, -50000, 0, 0, 0);
  TEST_ASSERT_EQUAL(0, lave.nbBrulantes());
}

void test_depart_et_brulures() {
  monde.initialiser(7);
  survie.commencer(monde, 1);
  for (int k = 0; k < 200; k++) survie.actualiser(DT, {});
  TEST_ASSERT_TRUE(survie.etat() == Etat::ATTENTE);  // rien ne commence sans le joueur
  TEST_ASSERT_EQUAL(0, survie.lave().nbBrulantes());
  Commande c;
  c.volant = 1;
  survie.actualiser(DT, c);
  TEST_ASSERT_TRUE(survie.evenements() & EVT_DEPART);
  // Dans la lave : une vie tout de suite, puis une toutes les BRULURE_S
  const int32_t i = Lave::caseDe(survie.tank().x), j = Lave::caseDe(survie.tank().y);
  for (int32_t dj = -1; dj <= 1; dj++)
    for (int32_t di = -1; di <= 1; di++) survie.laveModifiable().poser(i + di, j + dj, Lave::BRULANTE);
  survie.actualiser(DT, {});
  TEST_ASSERT_EQUAL(VIES - 1, survie.vies());
  for (float t = 0; t < BRULURE_S - 0.1f; t += DT) survie.actualiser(DT, {});
  TEST_ASSERT_EQUAL(VIES - 1, survie.vies());
  int fins = 0;
  for (float t = 0; t < BRULURE_S * VIES; t += DT) {
    survie.actualiser(DT, {});
    fins += (survie.evenements() & EVT_FIN) != 0;
  }
  TEST_ASSERT_TRUE(survie.etat() == Etat::FINI);
  TEST_ASSERT_EQUAL(1, fins);
  const float duree = survie.duree();
  survie.actualiser(DT, c);
  TEST_ASSERT_EQUAL_FLOAT(duree, survie.duree());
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
    monde.initialiser(900 + g * 17);
    survie.commencer(monde, 1);
    Commande c;
    for (int k = 0; k < 1500; k++) {
      if (k % 25 == 0) c = {tirer(5) ? 1.0f : -1.0f, (float)((int)tirer(3) - 1), 0};
      survie.actualiser(DT, c);
      if (survie.etat() == Etat::FINI) break;
      if (k % 300 != 299) continue;
      const float x = survie.tank().x, y = survie.tank().y;
      TEST_ASSERT_TRUE(survie.libre(x, y));
      bool sortie = false;
      for (int o = 0; o < 8 && !sortie; o++) {
        bool passe = true;
        for (int d = 1; d <= 5 && passe; d++) passe = survie.libre(x + d * sinf(o * 0.7854f), y - d * cosf(o * 0.7854f));
        sortie = passe;
      }
      TEST_ASSERT_TRUE_MESSAGE(sortie, "tank coince");
      verifies++;
    }
  }
  TEST_ASSERT_GREATER_THAN(20, verifies);
}

// Immobile, on meurt toujours : aucune cachette (ponts étroits compris)
void test_aucun_abri() {
  float max = 0;
  for (int g = 0; g < 10; g++) {
    monde.initialiser(500 + g * 31);
    survie.commencer(monde, g);
    if (g == 5) survie.placer(257, -1899, 0);  // pont où un robot a survécu 10 min
    Commande c;
    c.volant = 0.2f;
    while (survie.etat() != Etat::FINI && survie.duree() < 120) survie.actualiser(DT, c);
    TEST_ASSERT_TRUE(survie.etat() == Etat::FINI);
    TEST_ASSERT_GREATER_THAN(10, (int)survie.duree());
    max = fmaxf(max, survie.duree());
  }
  printf("  immobile : %.0f s au plus\n", max);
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
  }
  TEST_ASSERT_EQUAL(0x1234, image[128 * 128]);
}

// ---------- Combat ----------
namespace {
// Terrain dégagé : place libre de 110 px devant (vers la droite), tank posé tourné vers la droite
bool placeDegagee(float& px, float& py) {
  monde.initialiser(7);
  survie.commencer(monde, 1);
  for (int k = 0; k < 4000; k++) {
    const float x = (k % 63) * 19 - 600, y = (k / 63) * 19 - 600;
    survie.placer(x, y, 1.5707963f);
    bool ok = true;
    for (int d = -16; d <= 60 && ok; d += 4) ok = survie.libre(x + d, y);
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
  survie.actualiser(DT, c);
}
}  // namespace

void test_tir_et_munitions() {
  float x, y;
  TEST_ASSERT_TRUE(placeDegagee(x, y));
  TEST_ASSERT_FALSE(survie.tirer());  // pas encore partie
  demarrer();
  survie.combatModifiable().ajouterEnnemi(x + 40, y, 1.5707963f);  // il tourne le dos
  TEST_ASSERT_TRUE(survie.tirer());
  TEST_ASSERT_FALSE(survie.tirer());  // trop tôt
  TEST_ASSERT_EQUAL(OBUS_MAX - 1, survie.combat().obus());
  uint16_t evt = 0;
  for (int k = 0; k < 25; k++) {
    survie.actualiser(DT, {});
    evt |= survie.combat().evenements();
  }
  TEST_ASSERT_TRUE(evt & EVT_TOUCHE);
  TEST_ASSERT_EQUAL(1, survie.combat().ennemi(0).vies);
  survie.combatModifiable().poserCoeur(x, y);  // sur le joueur : ramassé, pas plus de VIES
  survie.actualiser(DT, {});
  TEST_ASSERT_TRUE(survie.combat().evenements() & EVT_COEUR);
  TEST_ASSERT_EQUAL(VIES, survie.vies());
  static Decor decorVide;
  decorVide.commencer(monde, x, y);
  for (int k = 0; k < (int)(RETOUR_OBUS_S / DT) + 5; k++) survie.combatModifiable().actualiser(DT, monde, decorVide, survie.lave(), survie.tank(), 5, 0, true);
  TEST_ASSERT_EQUAL(OBUS_MAX, survie.combat().obus());
}

void test_mine_du_joueur() {
  float x, y;
  TEST_ASSERT_TRUE(placeDegagee(x, y));
  demarrer();
  TEST_ASSERT_TRUE(survie.poserMine());
  for (int k = 0; k < 60; k++) survie.actualiser(DT, {});
  TEST_ASSERT_EQUAL(VIES, survie.vies());  // sans danger pour celui qui l'a posée
  survie.combatModifiable().ajouterEnnemi(survie.tank().x - 10, y, 0);
  survie.actualiser(DT, {});
  TEST_ASSERT_TRUE(survie.combat().evenements() & EVT_DETRUIT);  // d'un coup
  TEST_ASSERT_EQUAL(1, survie.combat().detruits());
  TEST_ASSERT_EQUAL((int)survie.duree() + POINTS_ENNEMI, survie.score());
}

void test_ennemi_brule() {
  float x, y;
  TEST_ASSERT_TRUE(placeDegagee(x, y));
  demarrer();
  survie.combatModifiable().ajouterEnnemi(x + 40, y, 0);
  for (int32_t j = -6; j <= 6; j++)
    for (int32_t i = -4; i <= 8; i++)
      survie.laveModifiable().poser(Lave::caseDe(x + 40) + i, Lave::caseDe(y) + j, i >= -3 ? Lave::BRULANTE : Lave::RIEN);
  int detruit = 0;
  for (int k = 0; k < 100; k++) {
    survie.actualiser(DT, {});
    detruit += (survie.combat().evenements() & EVT_DETRUIT) != 0;
  }
  TEST_ASSERT_EQUAL(1, detruit);
}

// Longues parties : ennemis jamais dans l'eau ni dans le décor, ni par-dessus le joueur ; ils arrivent
// hors de l'écran, tirent, et touchent un joueur immobile sans lui enlever 2 vies d'un coup
void test_ennemis() {
  int vols = 0, mines = 0, tirs = 0, coups = 0, max = 0, horsLave = 0, images = 0;
  for (int g = 0; g < 8; g++) {
    monde.initialiser(500 + g * 31);
    survie.commencer(monde, g + 3);
    Commande c;
    c.volant = 0.2f;
    bool avant[MAX_ENNEMIS] = {};
    while (survie.etat() != Etat::FINI && survie.duree() < 60) {
      const int vies = survie.vies();
      survie.actualiser(DT, c);
      const uint16_t evt = survie.combat().evenements();
      tirs += (evt & EVT_TIR_ENNEMI) != 0;
      coups += (evt & EVT_COUP) != 0;
      TEST_ASSERT_TRUE(survie.vies() >= vies - 2);
      max = survie.combat().nbEnnemis() > max ? survie.combat().nbEnnemis() : max;
      for (int k = 0; k < MAX_ENNEMIS; k++) {
        const Ennemi& e = survie.combat().ennemi(k);
        if (e.actif) {
          const float dx = fabsf(e.tank.x - survie.tank().x), dy = fabsf(e.tank.y - survie.tank().y);
          if (!avant[k]) TEST_ASSERT_TRUE(hypotf(dx, dy) > 95);
          TEST_ASSERT_TRUE(hypotf(dx, dy) > 8.5f);
          TEST_ASSERT_TRUE(survie.libre(e.tank.x, e.tank.y));
          images++;
          horsLave += !survie.lave().brule(e.tank.x, e.tank.y);
        }
        avant[k] = e.actif;
      }
    }
    mines += survie.combat().minesEnnemies();
    vols += survie.combat().vols();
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
    monde.initialiser(900 + g * 17);
    survie.commencer(monde, g + 1);
    TEST_ASSERT_FALSE(survie.depanner());
    Commande c;
    c.gaz = 1;
    c.volant = (g % 5 - 2) * 0.05f;
    bool bloque = false;
    float attente = 0;
    while (survie.etat() != Etat::FINI && survie.duree() < 25 && !bloque) {
      survie.actualiser(DT, c);
      attente = hypotf(survie.tank().vx, survie.tank().vy) < 1 ? attente + DT : 0;
      bloque = attente > 0.5f;
    }
    if (!bloque || survie.etat() == Etat::FINI) continue;
    demandes++;
    const float x = survie.tank().x, y = survie.tank().y;
    if (!survie.depanner()) continue;
    faits++;
    TEST_ASSERT_TRUE(hypotf(survie.tank().x - x, survie.tank().y - y) >= DEPANNAGE_MIN - 0.1f);
    TEST_ASSERT_TRUE(survie.libre(survie.tank().x, survie.tank().y));
    TEST_ASSERT_TRUE(survie.lave().etat(Lave::caseDe(survie.tank().x), Lave::caseDe(survie.tank().y)) < Lave::ANNONCEE);
    TEST_ASSERT_FALSE(survie.depanner());  // pas deux fois de suite
    const float x2 = survie.tank().x, y2 = survie.tank().y;
    c.volant = 0;
    for (int k = 0; k < 40; k++) survie.actualiser(DT, c);
    roulent += hypotf(survie.tank().x - x2, survie.tank().y - y2) > 12;
  }
  printf("  %d coinces, %d depannes, %d repartent tout droit\n", demandes, faits, roulent);
  TEST_ASSERT_GREATER_THAN(10, demandes);
  TEST_ASSERT_EQUAL(demandes, faits);
  TEST_ASSERT_GREATER_THAN(faits * 8 / 10, roulent);
}

// Le tank revient se coincer au même endroit : la 2e fois, il est remis loin du premier point
void test_depannage_repete() {
  int faits = 0;
  for (int g = 0; g < 30; g++) {
    monde.initialiser(900 + g * 17);
    survie.commencer(monde, g + 1);
    Commande c;
    c.gaz = 1;
    float attente = 0;
    while (survie.etat() != Etat::FINI && survie.duree() < 20 && attente < 0.3f) {
      survie.actualiser(DT, c);
      attente = hypotf(survie.tank().vx, survie.tank().vy) < 1 ? attente + DT : 0;
    }
    const float x = survie.tank().x, y = survie.tank().y, angle = survie.tank().angle;
    if (attente < 0.3f || !survie.depanner()) continue;
    const float ax = survie.tank().x, ay = survie.tank().y;
    survie.placer(x, y, angle);
    for (int k = 0; k < 160; k++) survie.actualiser(DT, c);
    if (survie.etat() == Etat::FINI || !survie.depanner()) continue;
    faits++;
    TEST_ASSERT_TRUE(hypotf(survie.tank().x - ax, survie.tank().y - ay) >= ECART_DEPANNAGES);
  }
  printf("  %d depannages repetes, tous ailleurs\n", faits);
  TEST_ASSERT_GREATER_THAN(15, faits);
}

// Joueur qui roule : les ennemis arrivent surtout devant lui
void test_arrivees_devant() {
  int devant = 0, total = 0;
  for (int g = 0; g < 60; g++) {
    monde.initialiser(3000 + g * 37);
    survie.commencer(monde, g + 1);
    Commande c;
    c.gaz = 1;
    bool avant[MAX_ENNEMIS] = {};
    while (survie.etat() != Etat::FINI && survie.duree() < 40) {
      const pixelroad::Voiture v = survie.tank();
      c.volant = hypotf(v.vx, v.vy) < 5 ? 1 : 0;  // tourne quand il est bloqué
      survie.actualiser(DT, c);
      for (int k = 0; k < MAX_ENNEMIS; k++) {
        const Ennemi& e = survie.combat().ennemi(k);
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
  Combat& c = survie.combatModifiable();
  c.ouvrir(Contenu::OBUS, VIES);  // tout est plein : des points
  TEST_ASSERT_TRUE(c.contenu() == Contenu::POINTS);
  TEST_ASSERT_EQUAL((int)survie.duree() + CAISSE_POINTS, survie.score());
  c.ouvrir(Contenu::MINES, VIES - 1);  // munitions pleines, une vie de moins : un cœur
  TEST_ASSERT_TRUE(c.contenu() == Contenu::COEUR);
  TEST_ASSERT_TRUE(survie.poserMine());
  c.ouvrir(Contenu::COEUR, VIES);  // toutes ses vies, obus pleins : des mines
  TEST_ASSERT_TRUE(c.contenu() == Contenu::MINES);
  TEST_ASSERT_EQUAL(MINES_MAX, survie.combat().mines());
  TEST_ASSERT_TRUE(survie.tirer());
  c.ouvrir(Contenu::RECHARGE, 1);
  TEST_ASSERT_EQUAL(OBUS_MAX, survie.combat().obus());
  // Ramassée en touchant
  TEST_ASSERT_TRUE(survie.tirer() || survie.combat().obus() == OBUS_MAX);
  c.poserCaisse(survie.tank().x, survie.tank().y);
  survie.actualiser(DT, {});
  TEST_ASSERT_TRUE(survie.combat().evenements() & EVT_CAISSE);
  TEST_ASSERT_EQUAL(0, survie.combat().nbCaisses());

  int vues = 0, presLave = 0;
  for (int g = 0; g < 12; g++) {
    monde.initialiser(500 + g * 31);
    survie.commencer(monde, g + 3);
    Commande cmd;
    cmd.gaz = 0.5f;
    cmd.volant = 0.15f;
    bool avant[PLACES_CAISSES] = {};
    int image = 0;
    while (survie.etat() != Etat::FINI && survie.duree() < 60) {
      if (++image % 240 == 0) survie.tirer();  // sans tirer, rien ne manque : pas de caisse
      survie.actualiser(DT, cmd);
      for (int k = 0; k < PLACES_CAISSES; k++) {
        float cx, cy;
        const bool la = survie.combat().caisse(k, cx, cy);
        if (la && !avant[k]) {
          vues++;
          TEST_ASSERT_TRUE(survie.libre(cx, cy));
          TEST_ASSERT_FALSE(survie.lave().brule(cx, cy));
          const int32_t i = Lave::caseDe(cx), j = Lave::caseDe(cy);
          bool pres = false;
          for (int b = -3; b <= 3; b++)
            for (int a = -3; a <= 3; a++) pres |= survie.lave().etat(i + a, j + b) >= Lave::ANNONCEE;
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
  Combat& c = survie.combatModifiable();
  c.ajouterEnnemi(x + 40, y, 1.5707963f);
  c.poserCaisse(x + 40, y);
  survie.actualiser(DT, {});
  TEST_ASSERT_TRUE(c.ennemi(0).voleur);
  TEST_ASSERT_EQUAL(0, c.nbCaisses());
  for (int n = 0; n < 6 && c.ennemi(0).actif; n++) {  // tirs à bout portant
    survie.placer(c.ennemi(0).tank.x - 18, c.ennemi(0).tank.y, 1.5707963f);
    survie.tirer();
    for (int k = 0; k < 30 && c.ennemi(0).actif; k++) survie.actualiser(DT, {});
  }
  TEST_ASSERT_FALSE(c.ennemi(0).actif);
  TEST_ASSERT_EQUAL(1, c.nbCaisses());
  // La caisse dorée : super bonus
  float cx = 0, cy = 0;
  for (int k = 0; k < PLACES_CAISSES; k++)
    if (c.caisse(k, cx, cy)) break;
  survie.placer(cx, cy, 0);
  survie.actualiser(DT, {});
  TEST_ASSERT_TRUE((c.evenements() & EVT_CAISSE) && (c.evenements() & EVT_COEUR));
  TEST_ASSERT_TRUE(c.contenu() == Contenu::SUPER);
  TEST_ASSERT_TRUE(c.mega() || c.rafale());
  TEST_ASSERT_EQUAL(OBUS_MAX, c.obus());
}

// Lave partout jusqu'à 150 px : le dépannage cherche plus loin
void test_depannage_lave_partout() {
  int faits = 0, essais = 0;
  for (int g = 0; g < 20; g++) {
    monde.initialiser(900 + g * 17);
    survie.commencer(monde, g + 1);
    Commande c;
    c.gaz = 1;
    float attente = 0;
    while (survie.etat() != Etat::FINI && survie.duree() < 20 && attente < 0.1f) {
      survie.actualiser(DT, c);
      attente = hypotf(survie.tank().vx, survie.tank().vy) < 1 ? attente + DT : 0;
    }
    if (attente < 0.1f) continue;
    essais++;
    const int32_t ci = Lave::caseDe(survie.tank().x), cj = Lave::caseDe(survie.tank().y);
    for (int32_t j = -18; j <= 18; j++)
      for (int32_t i = -18; i <= 18; i++)
        if (i * i + j * j < 18 * 18) survie.laveModifiable().poser(ci + i, cj + j, Lave::BRULANTE);
    if (!survie.depanner()) continue;
    faits++;
    TEST_ASSERT_FALSE(survie.lave().brule(survie.tank().x, survie.tank().y));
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
  Combat& c = survie.combatModifiable();
  c.ouvrir(Contenu::MEGA, VIES);
  TEST_ASSERT_TRUE(c.contenu() == Contenu::MEGA && c.mega());
  c.ouvrir(Contenu::MEGA, VIES - 1);  // un seul à la fois
  TEST_ASSERT_TRUE(c.contenu() == Contenu::COEUR);
  c.ajouterEnnemi(x + 35, y, 1.5707963f);
  c.ajouterEnnemi(x + 35, y + 12, 1.5707963f);
  c.ajouterEnnemi(x - 45, y, -1.5707963f);
  TEST_ASSERT_TRUE(survie.tirer());
  TEST_ASSERT_FALSE(c.mega());
  TEST_ASSERT_EQUAL(OBUS_MAX, c.obus());
  bool explose = false;
  for (int k = 0; k < 60 && !explose; k++) {
    survie.actualiser(DT, {});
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
  Combat& c = survie.combatModifiable();
  c.ouvrir(Contenu::RAFALE, VIES);
  TEST_ASSERT_TRUE(c.rafale());
  c.ouvrir(Contenu::MEGA, VIES - 1);  // une seule arme spéciale à la fois
  TEST_ASSERT_FALSE(c.mega());
  c.ajouterEnnemi(x + 35, y, 1.5707963f);
  TEST_ASSERT_TRUE(survie.tirer());
  TEST_ASSERT_FALSE(survie.tirer());  // déjà en train de tirer
  int coups = 0;
  for (int k = 0; k < 100; k++) {
    survie.actualiser(DT, {});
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
  monde.initialiser(7);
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
    monde.initialiser(graine);
    pixelroad::Objet objets[pixelroad::MAX_OBJETS];
    for (int32_t j = -12; j <= 12; j++)
      for (int32_t i = -12; i <= 12; i++) {
        const int n = monde.objets(i, j, objets);
        for (int k = 0; k < n; k++)
          if (objets[k].type == pixelroad::TypeObjet::CACTUS) {
            cactus = objets[k];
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

// Record : seul un score plus grand le remplace ; valeurs lues absurdes = pas de record
void test_record() {
  laverush::Record r;
  TEST_ASSERT_EQUAL_INT(0, r.score);
  TEST_ASSERT_FALSE(r.proposer(0, 3));
  TEST_ASSERT_TRUE(r.proposer(120, 95.5f));
  TEST_ASSERT_EQUAL_INT(120, r.score);
  TEST_ASSERT_EQUAL_FLOAT(95.5f, r.duree);
  TEST_ASSERT_FALSE(r.proposer(120, 200));  // égalité : le premier garde le record
  TEST_ASSERT_FALSE(r.proposer(80, 60));
  TEST_ASSERT_EQUAL_FLOAT(95.5f, r.duree);
  TEST_ASSERT_TRUE(r.proposer(251, 142));
  TEST_ASSERT_EQUAL_INT(251, r.score);
  r.fixer(-5, 10);
  TEST_ASSERT_EQUAL_INT(0, r.score);
  r.fixer(300, -1);
  TEST_ASSERT_EQUAL_INT(0, r.score);
  r.fixer(300, 150);
  TEST_ASSERT_EQUAL_INT(300, r.score);
  TEST_ASSERT_EQUAL_FLOAT(150, r.duree);
}

// Pas de nouvelle caisse tant que le joueur a tout (munitions et vies) ; il en revient une dès qu'il tire
void test_caisse_seulement_si_manque() {
  float x, y;
  TEST_ASSERT_TRUE(placeDegagee(x, y));
  demarrer();
  while (survie.duree() < PREMIERE_CAISSE_S + 5 && survie.vies() == VIES) survie.actualiser(DT, {});
  TEST_ASSERT_EQUAL(VIES, survie.vies());
  TEST_ASSERT_EQUAL(0, survie.combat().nbCaisses());
  TEST_ASSERT_TRUE(survie.tirer());
  const float debut = survie.duree();
  while (survie.duree() < debut + 3 && survie.combat().nbCaisses() == 0) survie.actualiser(DT, {});
  TEST_ASSERT_EQUAL(1, survie.combat().nbCaisses());
}

// Un arbre aussi s'écrase sous un tank : il ne gêne plus ; le joueur et les ennemis en sont freinés
void test_arbre_ecrase() {
  static Decor decor;
  static Lave lave;
  pixelroad::Objet arbre;
  bool trouve = false;
  monde.initialiser(1);
  pixelroad::Objet objets[pixelroad::MAX_OBJETS];
  for (int32_t j = -12; j <= 12 && !trouve; j++)
    for (int32_t i = -12; i <= 12 && !trouve; i++) {
      const int n = monde.objets(i, j, objets);
      for (int k = 0; k < n && !trouve; k++)
        if ((trouve = objets[k].type == pixelroad::TypeObjet::ARBRE)) arbre = objets[k];
    }
  TEST_ASSERT_TRUE(trouve);
  lave.commencer(1, arbre.x, arbre.y);
  decor.commencer(monde, arbre.x, arbre.y);
  TEST_ASSERT_TRUE(decor.arreteObus(arbre.x, arbre.y, lave));
  int arbres = 0;
  decor.ecraser(arbre.x, arbre.y, [&](float, float, pixelroad::TypeObjet t) { arbres += t == pixelroad::TypeObjet::ARBRE; });
  TEST_ASSERT_GREATER_THAN(0, arbres);
  TEST_ASSERT_TRUE(decor.estEcrase(arbre.x, arbre.y));
  static Combat combat;
  combat.commencer(1);
  combat.ajouterEnnemi(arbre.x, arbre.y, 0);
  combat.freiner(0);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, RALENTI_ARBRE_S, combat.ennemi(0).ralenti);
}

static void test_genres_selon_la_duree() {
  TEST_ASSERT_EQUAL(0, niveauDe(0));
  TEST_ASSERT_EQUAL(0, niveauDe(44.9f));
  TEST_ASSERT_EQUAL(1, niveauDe(45));
  TEST_ASSERT_EQUAL(2, niveauDe(75));
  TEST_ASSERT_EQUAL(NB_GENRES - 1, niveauDe(165));
  TEST_ASSERT_EQUAL(NB_GENRES - 1, niveauDe(1000));
}

static void test_genres_vies_et_dessin() {
  static Combat combat;
  static uint16_t image[128 * 128];
  combat.commencer(3);
  combat.ajouterEnnemi(20, 20, 0, Genre::GROS);
  combat.ajouterEnnemi(60, 60, 0, Genre::BLINDE);
  combat.ajouterEnnemi(90, 90, 0, Genre::KAMIKAZE);
  combat.ajouterEnnemi(40, 90, 0, Genre::TIREUR);
  TEST_ASSERT_EQUAL(VIES_GROS, combat.ennemi(0).vies);
  TEST_ASSERT_EQUAL(VIES_ENNEMI, combat.ennemi(1).vies);
  TEST_ASSERT_EQUAL(1, combat.ennemi(2).vies);
  combat.ennemiModifiable(1).champ = COUPS_CHAMP;
  combat.ennemiModifiable(3).visee = 0.2f;
  combat.ennemiModifiable(3).portee = 40;
  combat.dessinerSol(image, 128, 128, 0, 0);
  combat.dessinerTirs(image, 128, 128, 0, 0);
}

// Deux tirs font une ruine : on la traverse et elle n'arrête plus les obus
static void test_maison_en_ruines() {
  static Decor decor;
  static Lave lave;
  lave.commencer(1, 0, 0);
  pixelroad::Objet objets[pixelroad::MAX_OBJETS], maison{};
  bool trouvee = false;
  for (int32_t j = -20; j <= 20 && !trouvee; j++)
    for (int32_t i = -20; i <= 20 && !trouvee; i++)
      for (int k = 0, n = monde.objets(i, j, objets); k < n; k++)
        if (Decor::batiment(objets[k].type)) {
          maison = objets[k];
          trouvee = true;
          break;
        }
  TEST_ASSERT_TRUE(trouvee);
  decor.commencer(monde, maison.x, maison.y);
  TEST_ASSERT_TRUE(decor.arreteObus(maison.x, maison.y, lave));
  TEST_ASSERT_EQUAL(1, decor.toucherMaison(maison.x, maison.y, 1));
  TEST_ASSERT_EQUAL(2, decor.toucherMaison(maison.x, maison.y, 1));
  TEST_ASSERT_TRUE(decor.estRuine(maison.x, maison.y));
  TEST_ASSERT_FALSE(decor.arreteObus(maison.x, maison.y, lave));
  decor.reconstruire();
  TEST_ASSERT_TRUE(decor.arreteObus(maison.x, maison.y, lave));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_lave_annoncee);
  RUN_TEST(test_fenetre);
  RUN_TEST(test_depart_et_brulures);
  RUN_TEST(test_jamais_coince);
  RUN_TEST(test_aucun_abri);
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
  RUN_TEST(test_record);
  RUN_TEST(test_caisse_seulement_si_manque);
  RUN_TEST(test_arbre_ecrase);
  RUN_TEST(test_genres_selon_la_duree);
  RUN_TEST(test_genres_vies_et_dessin);
  RUN_TEST(test_maison_en_ruines);
  return UNITY_END();
}
