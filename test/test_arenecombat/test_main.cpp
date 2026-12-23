// Tests de la suite des arènes d'Arène Combat (pio test -e native)
#include <unity.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>

#include "arenes.h"
#include "armes.h"
#include "bonus.h"
#include "duel.h"
#include "effets.h"
#include "match.h"
#include "tuiles.h"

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
  monde.initialiser(graine, true);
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
    // Milieu de l'entrée : la barrière, qui bloque les voitures
    float x = a.x0(), y = a.y0();
    switch (a.entree.bord) {
      case HAUT: x += a.entree.centre; y += 1; break;
      case BAS: x += a.entree.centre; y += COTE_ARENE - 1; break;
      case DROITE: x += COTE_ARENE - 1; y += a.entree.centre; break;
      default: x += 1; y += a.entree.centre; break;
    }
    TEST_ASSERT_EQUAL(BARRIERE, a.cellule(x, y));
    TEST_ASSERT_FALSE(a.libre(x, y));
    // Milieu de la sortie : ouvert, et libre juste derrière (pour la franchir), pas plus loin
    float sx = a.x0(), sy = a.y0(), dx = 0, dy = 0;
    switch (a.sortie.bord) {
      case HAUT: sx += a.sortie.centre; sy += 1; dy = -1; break;
      case BAS: sx += a.sortie.centre; sy += COTE_ARENE - 1; dy = 1; break;
      case DROITE: sx += COTE_ARENE - 1; sy += a.sortie.centre; dx = 1; break;
      default: sx += 1; sy += a.sortie.centre; dx = -1; break;
    }
    TEST_ASSERT_TRUE(a.libre(sx, sy));
    TEST_ASSERT_FALSE(a.sorti(sx, sy));
    TEST_ASSERT_TRUE(a.libre(sx + dx * 8, sy + dy * 8));
    TEST_ASSERT_TRUE(a.sorti(sx + dx * 8, sy + dy * 8));
    TEST_ASSERT_FALSE(a.libre(sx + dx * (PROFONDEUR_SORTIE + 3), sy + dy * (PROFONDEUR_SORTIE + 3)));
    // À côté de la sortie, dehors : pas libre
    const float cote = LARGEUR_OUVERTURE / 2.0f + 4;
    TEST_ASSERT_FALSE(a.libre(sx + dx * 8 + dy * cote, sy + dy * 8 + dx * cote));
  });
}

void test_arrivees_libres_l_une_derriere_l_autre() {
  int alignees = 0;
  parcourir(GRAINE, NB_ARENES, [&](const Arene& a, const Arene*) {
    for (const Place& p : a.arrivees)
      for (int dy = -4; dy <= 4; dy += 2)
        for (int dx = -4; dx <= 4; dx += 2) TEST_ASSERT_TRUE(a.libre(p.x + dx, p.y + dy));
    const float dx = a.arrivees[0].x - a.arrivees[1].x, dy = a.arrivees[0].y - a.arrivees[1].y;
    TEST_ASSERT_TRUE(dx * dx + dy * dy >= 9 * 9);
    if (fabsf(sqrtf(dx * dx + dy * dy) - ECART_POURSUIVANT) < 0.01f) alignees++;
  });
  // Presque toujours le fuyard devant, le poursuivant derrière (sinon les places de départ)
  TEST_ASSERT_GREATER_THAN(NB_ARENES * 8 / 10, alignees);
}

void test_preparation_en_morceaux() {
  // Même arène qu'en une fois ; une centaine de morceaux au plus
  static Arene morceaux, dun;
  static PreparationArene p;
  monde.initialiser(GRAINE, true);
  preparerArene(monde, GRAINE, nullptr, arenes[0]);
  preparerArene(monde, GRAINE, &arenes[0], dun);
  p.commencer(monde, GRAINE, &arenes[0], morceaux);
  int n = 1;
  while (!p.avancer()) n++;
  TEST_ASSERT_TRUE(p.prete());
  TEST_ASSERT_LESS_OR_EQUAL(64 + 16 + 10 + 1, n);
  TEST_ASSERT_EQUAL(0, memcmp(dun.grille, morceaux.grille, sizeof(dun.grille)));
  TEST_ASSERT_EQUAL(dun.sortie.bord, morceaux.sortie.bord);
  TEST_ASSERT_EQUAL(dun.sortie.centre, morceaux.sortie.centre);
  TEST_ASSERT_EQUAL_FLOAT(dun.arrivees[0].x, morceaux.arrivees[0].x);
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


// ---------- Duel : les 2 voitures ----------
namespace {
Duel duel;
// Angle d'une voiture qui regarde dans la direction (dx, dy)
float angleVers(float dx, float dy) { return atan2f(dx, -dy); }
// Point au milieu de la sortie (px du monde) et direction vers l'extérieur
void milieuSortie(const Arene& a, float& x, float& y, float& dx, float& dy) {
  x = a.x0();
  y = a.y0();
  dx = dy = 0;
  switch (a.sortie.bord) {
    case HAUT: x += a.sortie.centre; dy = -1; break;
    case BAS: x += a.sortie.centre; y += COTE_ARENE; dy = 1; break;
    case DROITE: x += COTE_ARENE; y += a.sortie.centre; dx = 1; break;
    default: y += a.sortie.centre; dx = -1; break;
  }
}
// Arène dont la sortie est dégagée sur 36 px devant (voitures posées face à la sortie)
const Arene& areneSortieDegagee(float& x, float& y, float& dx, float& dy) {
  monde.initialiser(GRAINE, true);
  for (int n = 0;; n++) {
    Arene& a = arenes[n & 1];
    preparerArene(monde, GRAINE, n ? &arenes[(n - 1) & 1] : nullptr, a);
    milieuSortie(a, x, y, dx, dy);
    bool ok = true;
    for (int l = 2; l <= 36 && ok; l += 2)
      for (int t = -5; t <= 5 && ok; t++) ok = a.libre(x - dx * l + dy * t, y - dy * l + dx * t);
    if (ok) return a;
  }
}
}  // namespace

void test_duel_depart_et_conduite() {
  monde.initialiser(GRAINE, true);
  preparerArene(monde, GRAINE, nullptr, arenes[0]);
  const Arene& a = arenes[0];
  duel.commencer(monde, a);
  for (int k = 0; k < 2; k++) {
    TEST_ASSERT_EQUAL_FLOAT(a.departs[k].x, duel.voiture(k).x);
    TEST_ASSERT_FALSE(duel.contreDecor(duel.voiture(k).x, duel.voiture(k).y, duel.voiture(k).angle));
  }
  TEST_ASSERT_FALSE(Duel::chevauchent(a.departs[0].x, a.departs[0].y, a.departs[0].angle, a.departs[1].x,
                                      a.departs[1].y, a.departs[1].angle));
  // Les deux accélèrent tout droit 1 s : elles avancent, sans jamais toucher le décor
  Commande c[2];
  c[0].gaz = c[1].gaz = 1;
  const float x0 = duel.voiture(0).x, y0 = duel.voiture(0).y;
  for (int i = 0; i < 60; i++) {
    duel.actualiser(1 / 60.0f, c);
    for (int k = 0; k < 2; k++) TEST_ASSERT_FALSE(duel.contreDecor(duel.voiture(k).x, duel.voiture(k).y, duel.voiture(k).angle));
  }
  const float d = hypotf(duel.voiture(0).x - x0, duel.voiture(0).y - y0);
  TEST_ASSERT_GREATER_THAN(10, (int)d);
}

void test_duel_murs_et_barriere() {
  // Toutes les arènes : chaque voiture fonce 6 s en tournant (gaz et volant au hasard par
  // moments) ; jamais dans le décor, jamais sortie par l'entrée ni hors de l'arène
  monde.initialiser(GRAINE, true);
  for (int n = 0; n < 30; n++) {
    Arene& a = arenes[n & 1];
    preparerArene(monde, GRAINE, n ? &arenes[(n - 1) & 1] : nullptr, a);
    duel.commencer(monde, a);
    Commande c[2];
    for (int i = 0; i < 360; i++) {
      for (int k = 0; k < 2; k++) {
        c[k].gaz = (i / 40 + k) % 4 == 3 ? -1.0f : 1.0f;
        c[k].volant = ((i / 25 + n + k) % 3) - 1.0f;
      }
      duel.actualiser(1 / 60.0f, c);
      for (int k = 0; k < 2; k++) {
        if (duel.cachee(k)) continue;
        const Voiture& v = duel.voiture(k);
        TEST_ASSERT_FALSE(duel.contreDecor(v.x, v.y, v.angle));
        TEST_ASSERT_TRUE(v.x > a.x0() - PROFONDEUR_SORTIE && v.x < a.x0() + COTE_ARENE + PROFONDEUR_SORTIE);
        TEST_ASSERT_TRUE(v.y > a.y0() - PROFONDEUR_SORTIE && v.y < a.y0() + COTE_ARENE + PROFONDEUR_SORTIE);
      }
      TEST_ASSERT_FALSE(Duel::chevauchent(duel.voiture(0).x, duel.voiture(0).y, duel.voiture(0).angle,
                                          duel.voiture(1).x, duel.voiture(1).y, duel.voiture(1).angle) &&
                        !duel.cachee(0) && !duel.cachee(1));
      if (duel.changementDemande()) break;
    }
  }
}

void test_duel_choc_entre_voitures() {
  // Face à face à 30 px, toutes deux à fond : choc, elles ne se chevauchent jamais et repartent
  // en arrière l'une de l'autre
  float x, y, dx, dy;
  const Arene& a = areneSortieDegagee(x, y, dx, dy);
  duel.commencer(monde, a);
  // Au centre de l'arène, sur un axe libre
  float cx = 0, cy = 0;
  bool trouve = false;
  for (int gy = 10; gy < 54 && !trouve; gy++)
    for (int gx = 10; gx < 54 && !trouve; gx++) {
      cx = a.x0() + gx * PAS_GRILLE;
      cy = a.y0() + gy * PAS_GRILLE;
      trouve = true;
      for (int l = -24; l <= 24 && trouve; l++)
        for (int t = -4; t <= 4 && trouve; t++) trouve = a.libre(cx + l, cy + t);
    }
  TEST_ASSERT_TRUE(trouve);
  duel.placer(0, cx - 15, cy, angleVers(1, 0));
  duel.placer(1, cx + 15, cy, angleVers(-1, 0));
  Commande c[2];
  c[0].gaz = c[1].gaz = 1;
  bool choc = false;
  for (int i = 0; i < 60; i++) {
    duel.actualiser(1 / 60.0f, c);
    choc |= (duel.evenements() & EVT_CHOC) != 0;
    TEST_ASSERT_FALSE(Duel::chevauchent(duel.voiture(0).x, duel.voiture(0).y, duel.voiture(0).angle,
                                        duel.voiture(1).x, duel.voiture(1).y, duel.voiture(1).angle));
    if (choc) break;
  }
  TEST_ASSERT_TRUE(choc);
  // Après le choc (sans gaz) : elles s'écartent
  c[0].gaz = c[1].gaz = 0;
  TEST_ASSERT_TRUE(duel.voiture(0).vx < 0 || duel.voiture(1).vx > 0);
}

// Deux voitures à l'arrêt, la 0 tournée vers la sortie et la 1 12 px devant elle
const Arene& faceASortie(float& x, float& y, float& dx, float& dy) {
  const Arene& a = areneSortieDegagee(x, y, dx, dy);
  duel.commencer(monde, a);
  duel.placer(0, x - dx * 30, y - dy * 30, angleVers(dx, dy));
  duel.placer(1, x - dx * 12, y - dy * 12, angleVers(dx, dy));
  return a;
}

void test_canon() {
  float x, y, dx, dy;
  Armes armes;
  faceASortie(x, y, dx, dy);
  armes.nouvelleManche();
  auto attendre = [&](int images, uint8_t intouchables) {
    uint8_t touchees = 0;
    for (int i = 0; i < images; i++) touchees |= armes.actualiser(0.02f, duel, intouchables);
    return touchees;
  };
  // Il touche la voiture devant, une fois, et pas le tireur ; pas deux tirs trop rapprochés
  TEST_ASSERT_TRUE(armes.tirer(0, duel));
  TEST_ASSERT_FALSE(armes.tirer(0, duel));
  TEST_ASSERT_EQUAL(OBUS_PAR_MANCHE - 1, armes.obus(0));
  TEST_ASSERT_EQUAL(2, attendre(30, 0));
  // Intouchable : l'obus s'arrête dessus, sans effet
  TEST_ASSERT_TRUE(armes.tirer(0, duel));
  TEST_ASSERT_EQUAL(0, attendre(30, 2));
  TEST_ASSERT_EQUAL(0, attendre(30, 0));
  // Contre un mur (dos à la sortie ou vers le côté) : jamais de voiture touchée, il finit par exploser
  duel.placer(0, x - dx * 30, y - dy * 30, angleVers(-dx, -dy));
  TEST_ASSERT_TRUE(armes.tirer(0, duel));
  bool impact = false;
  for (int i = 0; i < 60; i++) {
    TEST_ASSERT_EQUAL(0, armes.actualiser(0.02f, duel, 0));
    impact |= (armes.evenements() & EVT_IMPACT) != 0;
  }
  TEST_ASSERT_TRUE(impact);
  // Munitions épuisées, puis rendues à la manche suivante ; gardées au changement d'arène
  while (armes.obus(0)) {
    attendre(30, 0);
    TEST_ASSERT_TRUE(armes.tirer(0, duel));
  }
  attendre(30, 0);
  TEST_ASSERT_FALSE(armes.tirer(0, duel));
  armes.vider();
  TEST_ASSERT_EQUAL(0, armes.obus(0));
  TEST_ASSERT_EQUAL(OBUS_PAR_MANCHE, armes.obus(1));
  armes.nouvelleManche();
  TEST_ASSERT_EQUAL(OBUS_PAR_MANCHE, armes.obus(0));
}

// Un obus passe au-dessus de l'eau, mais pas à travers un objet
void test_obus_eau_et_objets() {
  static Arene a;
  float x, y, dx, dy;
  a = faceASortie(x, y, dx, dy);
  for (int cas = 0; cas < 2; cas++) {
    // Une barre de 4 px entre les deux voitures, sur toute la largeur
    static Arene b;
    b = a;
    for (int g = 0; g < COTE_GRILLE * COTE_GRILLE; g++) {
      const float px = b.x0() + (g % COTE_GRILLE + 0.5f) * PAS_GRILLE, py = b.y0() + (g / COTE_GRILLE + 0.5f) * PAS_GRILLE;
      const float recul = (x - px) * dx + (y - py) * dy;
      if (recul > 19 && recul < 23) b.grille[g] = cas ? OBJET : EAU;
    }
    duel.commencer(monde, b);
    duel.placer(0, x - dx * 30, y - dy * 30, angleVers(dx, dy));
    duel.placer(1, x - dx * 12, y - dy * 12, angleVers(dx, dy));
    Armes armes;
    armes.nouvelleManche();
    TEST_ASSERT_TRUE(armes.tirer(0, duel));
    uint8_t touchees = 0;
    for (int i = 0; i < 30; i++) touchees |= armes.actualiser(0.02f, duel, 0);
    TEST_ASSERT_EQUAL(cas ? 0 : 2, touchees);
  }
}

void test_mines() {
  float x, y, dx, dy;
  Armes armes;
  faceASortie(x, y, dx, dy);
  armes.nouvelleManche();
  auto attendre = [&](float duree, uint8_t intouchables) {
    uint8_t touchees = 0;
    for (float t = 0; t < duree; t += 0.02f) touchees |= armes.actualiser(0.02f, duel, intouchables);
    return touchees;
  };
  // Posée par la 1, 9 px derrière elle ; la 0 avance dessus
  TEST_ASSERT_TRUE(armes.poser(1, duel));
  TEST_ASSERT_EQUAL(MINES_PAR_MANCHE - 1, armes.mines(1));
  TEST_ASSERT_FALSE(armes.poser(1, duel));  // pas deux d'un coup
  TEST_ASSERT_EQUAL(MINES_PAR_MANCHE - 1, armes.mines(1));
  TEST_ASSERT_EQUAL(0, attendre(2, 0));  // personne dessus
  duel.placer(0, x - dx * 21, y - dy * 21, angleVers(dx, dy));
  duel.placer(1, x - dx * 6, y - dy * 6, angleVers(dx, dy));
  TEST_ASSERT_EQUAL(0, attendre(0.2f, 1));  // intouchable : elle attend
  TEST_ASSERT_EQUAL(1, attendre(0.2f, 0));
  TEST_ASSERT_EQUAL(0, attendre(0.2f, 0));  // une seule fois
  // Pas active avant 1 s, et elle touche aussi celui qui l'a posée
  TEST_ASSERT_TRUE(armes.poser(0, duel));
  duel.placer(0, x - dx * 30, y - dy * 30, angleVers(dx, dy));
  TEST_ASSERT_EQUAL(0, attendre(ARMEMENT_MINE_S - 0.1f, 0));
  TEST_ASSERT_EQUAL(1, attendre(0.3f, 0));
  // Plus rien après un changement d'arène
  duel.placer(0, x - dx * 21, y - dy * 21, angleVers(dx, dy));
  TEST_ASSERT_TRUE(armes.poser(0, duel));
  armes.vider();
  duel.placer(0, x - dx * 30, y - dy * 30, angleVers(dx, dy));
  TEST_ASSERT_EQUAL(0, attendre(2, 0));
  TEST_ASSERT_TRUE(armes.poser(0, duel));
  attendre(RECHARGE_MINE_S + 0.1f, 3);
  TEST_ASSERT_EQUAL(0, armes.mines(0));
  TEST_ASSERT_FALSE(armes.poser(0, duel));  // plus de mines
  // À sec : plus personne n'a de munitions
  while (armes.mines(1)) {
    TEST_ASSERT_TRUE(armes.poser(1, duel));
    attendre(RECHARGE_MINE_S + 0.1f, 3);
  }
  for (int k = 0; k < 2; k++)
    while (armes.obus(k)) {
      attendre(1, 3);
      armes.tirer(k, duel);
    }
  TEST_ASSERT_TRUE(armes.aSec());  // même s'il reste des mines posées
  armes.ajouter(0, BONUS_OBUS, BONUS_MINES);
  TEST_ASSERT_EQUAL(BONUS_OBUS, armes.obus(0));
  TEST_ASSERT_EQUAL(BONUS_MINES, armes.mines(0));
  TEST_ASSERT_FALSE(armes.aSec());
  for (int n = 0; n < 5; n++) armes.ajouter(0, BONUS_OBUS, BONUS_MINES);
  TEST_ASSERT_EQUAL(OBUS_PAR_MANCHE, armes.obus(0));
  TEST_ASSERT_EQUAL(MINES_PAR_MANCHE, armes.mines(0));
}

// Traces des explosions : sol noirci une seule fois autour du point touché, eau intacte
void test_traces() {
  static uint16_t fond[COTE_ARENE * COTE_ARENE];
  constexpr uint16_t SOL = 0x7E0F;
  float x, y, dx, dy;
  Armes armes;
  faceASortie(x, y, dx, dy);
  armes.nouvelleManche();
  const Arene& a = duel.arene();
  for (int i = 0; i < COTE_ARENE * COTE_ARENE; i++) fond[i] = i % 3 ? SOL : pixelroad::EAU_REPERE + i % 4;
  TEST_ASSERT_TRUE(armes.poser(1, duel));
  armes.noircirFond(a, fond);
  for (int i = 0; i < COTE_ARENE * COTE_ARENE; i++)
    TEST_ASSERT_EQUAL(i % 3 ? SOL : pixelroad::EAU_REPERE + i % 4, fond[i]);  // rien avant l'explosion
  duel.placer(0, x - dx * 21, y - dy * 21, angleVers(dx, dy));
  duel.placer(1, x - dx * 6, y - dy * 6, angleVers(dx, dy));
  for (int n = 0; n < 60 && !(armes.evenements() & EVT_MINE); n++) armes.actualiser(0.02f, duel, 0);
  TEST_ASSERT_TRUE(armes.evenements() & EVT_MINE);
  armes.noircirFond(a, fond);
  int noircis = 0;
  for (int i = 0; i < COTE_ARENE * COTE_ARENE; i++) {
    if (i % 3 == 0) {
      TEST_ASSERT_EQUAL(pixelroad::EAU_REPERE + i % 4, fond[i]);
    } else if (fond[i] != SOL) {
      noircis++;
      TEST_ASSERT_FALSE(pixelroad::estEau(fond[i]));
      TEST_ASSERT_LESS_THAN(SOL >> 5 & 63, fond[i] >> 5 & 63);
      const float ex = i % COTE_ARENE + a.x0() - duel.voiture(0).x, ey = i / COTE_ARENE + a.y0() - duel.voiture(0).y;
      TEST_ASSERT_LESS_THAN_FLOAT(RAYON_TRACE_MINE + 10, hypotf(ex, ey));
    }
  }
  TEST_ASSERT_GREATER_THAN(100, noircis);  // ~314 px, dont 2 sur 3 en sol
  static uint16_t avant[COTE_ARENE * COTE_ARENE];
  memcpy(avant, fond, sizeof(fond));
  armes.noircirFond(a, fond);
  TEST_ASSERT_EQUAL_MEMORY(avant, fond, sizeof(fond));
}

// Arènes allégées : presque jamais noyées (avant : une sur dix avait plus de 25 % d'eau)
void test_peu_d_eau_et_d_objets() {
  int noyees = 0, chargees = 0;
  parcourir(GRAINE, NB_ARENES, [&](const Arene& a, const Arene*) {
    int eau = 0, objets = 0;
    for (uint8_t c : a.grille) {
      eau += c == EAU;
      objets += c == OBJET;
    }
    if (eau * 4 > COTE_GRILLE * COTE_GRILLE) noyees++;
    if (objets * 12 > COTE_GRILLE * COTE_GRILLE) chargees++;
  });
  TEST_ASSERT_LESS_THAN(NB_ARENES / 20, noyees);
  TEST_ASSERT_LESS_THAN(NB_ARENES / 20, chargees);
}

// Places des bonus : assez nombreuses, atteintes par une voiture, pas sous le score
void test_places_des_bonus() {
  for (uint32_t graine = 1; graine <= 3; graine++)
    parcourir(graine * 777, NB_ARENES, [&](const Arene& a, const Arene*) {
      TEST_ASSERT_GREATER_OR_EQUAL(PLACES_BONUS_MIN, a.nbBonus);
      TEST_ASSERT_TRUE(passage(a));
      for (int k = 0; k < a.nbBonus; k++) {
        const float x = a.bonus[k].x, y = a.bonus[k].y;
        for (int dy = -4; dy <= 4; dy++)
          for (int dx = -4; dx <= 4; dx++) TEST_ASSERT_TRUE(a.libre(x + dx, y + dy));
        TEST_ASSERT_FALSE(y - a.y0() < 24 && (x - a.x0() < 22 || x - a.x0() > COTE_ARENE - 22));
        for (int l = 0; l < k; l++) TEST_ASSERT_TRUE(hypotf(a.bonus[l].x - x, a.bonus[l].y - y) >= 10);
      }
    });
}

// Hors route : la voiture garde au moins 65 % de sa vitesse sur route, et la route reste plus rapide
void test_sols_moins_lents() {
  using pixelroad::Sol;
  const float route = adherenceCombat(Sol::ROUTE).vitesseMax;
  for (Sol s : {Sol::HERBE, Sol::CHAMP, Sol::TERRE, Sol::SABLE, Sol::NEIGE}) {
    Voiture v;
    for (int k = 0; k < 360; k++) conduire(v, {1, 0}, adherenceCombat(s), pixelroad::PAS_S);
    TEST_ASSERT_TRUE(v.vitesseAvant() >= 0.65f * route && v.vitesseAvant() < route);
    TEST_ASSERT_TRUE(v.vitesseAvant() > pixelroad::adherence(s).vitesseMax);
  }
}

// Traces de pneus : une voiture à fond qui braque marque le fond, jamais le mur, l'eau ni le décor
void test_traces_de_pneus() {
  static uint16_t fond[COTE_ARENE * COTE_ARENE], avant[COTE_ARENE * COTE_ARENE];
  static uint16_t tuile[CASE * CASE];
  static uint8_t sols[(CASE + 2) * (CASE + 2)];
  monde.initialiser(GRAINE, true);
  int marques = 0;
  for (int n = 0; n < 6; n++) {
    Arene& a = arenes[n & 1];
    preparerArene(monde, GRAINE, n ? &arenes[(n - 1) & 1] : nullptr, a);
    for (int k = 0; k < 4; k++) {
      const int32_t i = a.ci + k % 2, j = a.cj + k / 2;
      for (int y = 0; y < CASE + 2; y++)
        for (int x = 0; x < CASE + 2; x++)
          sols[y * (CASE + 2) + x] = (uint8_t)monde.sol(i * CASE + x - 1 + 0.5f, j * CASE + y - 1 + 0.5f);
      pixelroad::peindreTuile(monde, i, j, sols, tuile);
      peindreArene(a, i, j, tuile);
      for (int y = 0; y < CASE; y++)
        memcpy(&fond[((k / 2) * CASE + y) * COTE_ARENE + (k % 2) * CASE], &tuile[y * CASE], CASE * 2);
    }
    memcpy(avant, fond, sizeof(fond));
    duel.commencer(monde, a);
    pixelroad::Traces traces;
    Commande c[2];
    c[0].gaz = 1;
    for (int s = 0; s < 200 && !duel.cachee(0); s++) {
      c[0].volant = s > 40 ? (s / 50) % 2 * 2 - 1 : 0;
      duel.actualiser(0.02f, c);
      if (duel.cachee(0)) break;
      traces.avancer(duel.voiture(0), c[0], duel.sol(0),
                     [&](float x, float y, pixelroad::GenreTrace g) { marquerTrace(a, monde, fond, x, y, g); });
    }
    for (int k = 0; k < COTE_ARENE * COTE_ARENE; k++) {
      if (fond[k] == avant[k]) continue;
      marques++;
      const uint8_t cel = a.grille[(k / COTE_ARENE / PAS_GRILLE) * COTE_GRILLE + k % COTE_ARENE / PAS_GRILLE];
      TEST_ASSERT_TRUE(cel == LIBRE || cel == PISTE);
      TEST_ASSERT_FALSE(pixelroad::estEau(avant[k]) || pixelroad::estEau(fond[k]));
    }
  }
  printf("  %d pixels marques dans 6 arenes\n", marques);
  TEST_ASSERT_GREATER_THAN(150, marques);
}

// Voiture détruite : explosions qui se suivent, finies avant le score, puis plus rien
void test_voiture_detruite() {
  static uint16_t image[COTE_ARENE * COTE_ARENE];
  float x, y, dx, dy;
  const Arene& a = faceASortie(x, y, dx, dy);
  Armes armes;
  armes.nouvelleManche();
  armes.detruire(a.x0() + 64, a.y0() + 64);
  auto allumes = [&] {
    memset(image, 0, sizeof(image));
    armes.dessinerTirs(image, COTE_ARENE, COTE_ARENE, (int32_t)a.x0(), (int32_t)a.y0());
    int n = 0;
    for (uint16_t p : image) n += p != 0;
    return n;
  };
  int maxi = 0;
  for (int s = 0; s < 30; s++) {
    armes.animer(0.02f);
    maxi = allumes() > maxi ? allumes() : maxi;
  }
  TEST_ASSERT_GREATER_THAN(200, maxi);  // une explosion seule : ~190 px au plus
  for (int s = 0; s < 20; s++) armes.animer(0.02f);  // 1 s en tout
  TEST_ASSERT_EQUAL(0, allumes());
}

void test_bonus() {
  float x, y, dx, dy;
  const Arene& a = faceASortie(x, y, dx, dy);
  Bonus bonus;
  TypeBonus t;
  int vus[(int)TypeBonus::NB] = {};
  for (uint32_t graine = 1; graine <= 60; graine++) {
    bonus.placer(duel, graine);
    TEST_ASSERT_TRUE(bonus.present(0) && bonus.present(1) && !bonus.present(2));
    TEST_ASSERT_TRUE(bonus.type(0) != bonus.type(1));
    TEST_ASSERT_TRUE(bonus.x(0) != bonus.x(1) || bonus.y(0) != bonus.y(1));
    vus[(int)bonus.type(0)]++;
  }
  for (int n : vus) TEST_ASSERT_GREATER_THAN(5, n);
  // Pris par la voiture qui passe dessus, une fois ; remplacé ailleurs 10 s plus tard
  const float bx = bonus.x(0), by = bonus.y(0);
  const TypeBonus type = bonus.type(0);
  duel.placer(1, bx, by, 0);
  bonus.actualiser(0.02f, duel, false);
  TEST_ASSERT_TRUE(bonus.pris(1, t) && t == type);
  TEST_ASSERT_FALSE(bonus.pris(0, t));
  duel.placer(1, x - dx * 12, y - dy * 12, angleVers(dx, dy));
  for (float s = 0; s < DELAI_BONUS_S - 0.5f; s += 0.02f) {
    bonus.actualiser(0.02f, duel, false);
    TEST_ASSERT_FALSE(bonus.present(0) || bonus.pris(1, t));
  }
  for (int n = 0; n < 50; n++) bonus.actualiser(0.02f, duel, false);
  TEST_ASSERT_TRUE(bonus.present(0));
  TEST_ASSERT_TRUE(bonus.x(0) != bx || bonus.y(0) != by);
  TEST_ASSERT_TRUE(a.libre(bonus.x(0), bonus.y(0)));
  // Plus de munitions chez personne : toujours un bonus munitions, tout de suite, et un seul
  for (uint32_t graine = 1; graine <= 60; graine++) {
    bonus.placer(duel, graine);
    for (int n = 0; n < 5; n++) bonus.actualiser(0.02f, duel, true);
    int munitions = 0;
    for (int n = 0; n < Bonus::EMPLACEMENTS; n++) munitions += bonus.present(n) && bonus.type(n) == TypeBonus::MUNITIONS;
    TEST_ASSERT_EQUAL(1, munitions);
  }
}

void test_bouclier_et_reparation() {
  Match m;
  m.commencer();
  m.reparer(0);
  TEST_ASSERT_EQUAL(VIES_MAX, m.vies(0));
  m.proteger(0);
  TEST_ASSERT_FALSE(m.toucher(0));  // arrêté par le bouclier, perdu
  TEST_ASSERT_FALSE(m.bouclier(0));
  TEST_ASSERT_EQUAL(VIES_MAX, m.vies(0));
  TEST_ASSERT_TRUE(m.toucher(0));
  m.proteger(0);
  TEST_ASSERT_FALSE(m.toucher(0));  // intouchable : le bouclier reste
  TEST_ASSERT_TRUE(m.bouclier(0));
  m.reparer(0);
  TEST_ASSERT_EQUAL(VIES_MAX, m.vies(0));
  m.nouvelleManche();
  TEST_ASSERT_FALSE(m.bouclier(0));
  // Il disparaît au bout de 10 s ; en reprendre un remet la durée au départ
  m.proteger(0);
  for (int n = 0; n < 45; n++) m.actualiser(0.1f);
  TEST_ASSERT_TRUE(m.bouclier(0) && !m.bouclierFaiblit(0));
  m.proteger(0);
  for (int n = 0; n < 80; n++) m.actualiser(0.1f);
  TEST_ASSERT_TRUE(m.bouclier(0) && m.bouclierFaiblit(0));
  for (int n = 0; n < 25; n++) m.actualiser(0.1f);
  TEST_ASSERT_FALSE(m.bouclier(0) || m.bouclierFaiblit(0));
  TEST_ASSERT_TRUE(m.toucher(0));
}

// Remise sur la route : dans beaucoup d'arènes, une voiture qui a foncé dans le décor repart d'un
// endroit accessible, hors de l'eau et des ponts, loin de l'autre voiture et des mines
void test_remise_sur_la_route() {
  int faites = 0, loin = 0;
  monde.initialiser(GRAINE, true);
  for (int n = 0; n < 80; n++) {
    Arene& a = arenes[n & 1];
    preparerArene(monde, GRAINE, n ? &arenes[(n - 1) & 1] : nullptr, a);
    duel.commencer(monde, a);
    Place mine = a.departs[1];
    TEST_ASSERT_FALSE(duel.depanner(0, &mine, 1));  // rien touché
    Commande c[2];
    c[0].gaz = 1;
    c[0].volant = (n % 3 - 1) * 0.4f;
    for (int i = 0; i < 300 && !duel.cachee(0); i++) duel.actualiser(0.02f, c);
    if (duel.cachee(0)) {
      TEST_ASSERT_FALSE(duel.depanner(0, &mine, 1));
      continue;
    }
    const float ax = duel.voiture(0).x, ay = duel.voiture(0).y;
    if (!duel.depanner(0, &mine, 1)) continue;
    faites++;
    const Voiture& v = duel.voiture(0);
    TEST_ASSERT_TRUE(a.accessible(v.x, v.y));
    for (int o = 0; o < 8; o++) TEST_ASSERT_FALSE(duel.contreDecor(v.x, v.y, o * 3.14159265f / 4));
    const pixelroad::Sol sol = monde.sol(v.x, v.y);
    TEST_ASSERT_TRUE(sol != pixelroad::Sol::PONT && sol != pixelroad::Sol::EAU);
    TEST_ASSERT_TRUE(hypotf(v.x - mine.x, v.y - mine.y) >= ECART_DEPANNAGE);
    TEST_ASSERT_TRUE(hypotf(v.x - duel.voiture(1).x, v.y - duel.voiture(1).y) >= ECART_DEPANNAGE);
    TEST_ASSERT_TRUE(v.vx == 0 && v.vy == 0);
    if (hypotf(v.x - ax, v.y - ay) > 50) loin++;
    TEST_ASSERT_FALSE(duel.depanner(0, &mine, 1));  // pas deux de suite
  }
  TEST_ASSERT_GREATER_THAN(40, faites);
  TEST_ASSERT_LESS_THAN(faites / 8, loin);  // près de l'endroit où elle était bloquée
}

void test_match() {
  Match m;
  m.commencer();
  TEST_ASSERT_EQUAL(VIES_MAX, m.vies(0));
  TEST_ASSERT_TRUE(m.toucher(0));
  TEST_ASSERT_EQUAL(VIES_MAX - 1, m.vies(0));
  TEST_ASSERT_FALSE(m.toucher(0));  // intouchable juste après
  TEST_ASSERT_TRUE(m.toucher(1));   // pas l'autre
  m.actualiser(DUREE_INTOUCHABLE_S - 0.1f);
  TEST_ASSERT_TRUE(m.intouchable(0));
  m.actualiser(0.2f);
  TEST_ASSERT_FALSE(m.intouchable(0));
  // La voiture 0 perd toutes les manches : match en MANCHES_POUR_GAGNER manches
  for (int n = 1; n <= MANCHES_POUR_GAGNER; n++) {
    m.nouvelleManche();
    TEST_ASSERT_EQUAL(VIES_MAX, m.vies(0));
    TEST_ASSERT_EQUAL(-1, m.gagnantManche());
    TEST_ASSERT_EQUAL(-1, m.gagnantMatch());
    for (int v = 0; v < VIES_MAX; v++) {
      TEST_ASSERT_TRUE(m.toucher(0));
      m.actualiser(DUREE_INTOUCHABLE_S + 0.1f);
    }
    TEST_ASSERT_EQUAL(1, m.gagnantManche());
    TEST_ASSERT_EQUAL(n, m.manches(1));
    TEST_ASSERT_FALSE(m.toucher(0));  // manche finie : plus rien ne compte
    TEST_ASSERT_FALSE(m.toucher(1));
  }
  TEST_ASSERT_EQUAL(1, m.gagnantMatch());
  TEST_ASSERT_EQUAL(0, m.manches(0));
  m.commencer();
  TEST_ASSERT_EQUAL(0, m.manches(1));
  TEST_ASSERT_EQUAL(-1, m.gagnantMatch());
}

void test_duel_pousser() {
  // Une voiture à l'arrêt poussée par l'autre avance
  float x, y, dx, dy;
  const Arene& a = areneSortieDegagee(x, y, dx, dy);
  duel.commencer(monde, a);
  // Poussée vers la sortie, sur 20 px dégagés : la poussée (derrière) recule, la poussante avance
  duel.placer(1, x - dx * 14, y - dy * 14, angleVers(dx, dy));
  duel.placer(0, x - dx * 26, y - dy * 26, angleVers(dx, dy));
  const float depart = duel.voiture(1).x * dx + duel.voiture(1).y * dy;
  Commande c[2];
  c[0].gaz = 1;
  for (int i = 0; i < 60; i++) duel.actualiser(1 / 60.0f, c);
  TEST_ASSERT_GREATER_THAN(4, (int)(duel.voiture(1).x * dx + duel.voiture(1).y * dy - depart));
}

void test_duel_sortie_et_changement() {
  float x, y, dx, dy;
  const Arene& a = areneSortieDegagee(x, y, dx, dy);
  duel.commencer(monde, a);
  duel.placer(0, x - dx * 8, y - dy * 8, angleVers(dx, dy));
  Commande c[2];
  c[0].gaz = 1;
  bool sortie = false;
  for (int i = 0; i < 120 && !duel.cachee(0); i++) {
    duel.actualiser(1 / 60.0f, c);
    sortie |= (duel.evenements() & EVT_SORTIE) != 0;
  }
  TEST_ASSERT_TRUE(duel.cachee(0));
  TEST_ASSERT_TRUE(sortie);
  TEST_ASSERT_EQUAL(0, duel.fuyard());
  TEST_ASSERT_FALSE(duel.cachee(1));
  TEST_ASSERT_FALSE(duel.changementDemande());
  // Le poursuivant ne suit pas : changement au bout de DELAI_POURSUITE_S
  c[0].gaz = 0;
  for (int i = 0; i < (int)(DELAI_POURSUITE_S * 60) - 30; i++) duel.actualiser(1 / 60.0f, c);
  TEST_ASSERT_FALSE(duel.changementDemande());
  for (int i = 0; i < 60; i++) duel.actualiser(1 / 60.0f, c);
  TEST_ASSERT_TRUE(duel.changementDemande());
  // Arène suivante : fuyard devant, poursuivant derrière, visibles, à l'arrêt
  static Arene suivante;
  preparerArene(monde, GRAINE, &a, suivante);
  duel.changerArene(suivante);
  TEST_ASSERT_FALSE(duel.changementDemande());
  TEST_ASSERT_EQUAL(-1, duel.fuyard());
  TEST_ASSERT_EQUAL_FLOAT(suivante.arrivees[0].x, duel.voiture(0).x);
  TEST_ASSERT_EQUAL_FLOAT(suivante.arrivees[1].y, duel.voiture(1).y);
  TEST_ASSERT_FALSE(duel.cachee(0) || duel.cachee(1));
  TEST_ASSERT_EQUAL_FLOAT(0, duel.voiture(0).vx);
}

void test_duel_les_deux_sortent() {
  float x, y, dx, dy;
  const Arene& a = areneSortieDegagee(x, y, dx, dy);
  duel.commencer(monde, a);
  duel.placer(1, x - dx * 8, y - dy * 8, angleVers(dx, dy));
  duel.placer(0, x - dx * 20, y - dy * 20, angleVers(dx, dy));
  Commande c[2];
  c[0].gaz = c[1].gaz = 1;
  for (int i = 0; i < 240 && !duel.changementDemande(); i++) duel.actualiser(1 / 60.0f, c);
  TEST_ASSERT_TRUE(duel.changementDemande());
  TEST_ASSERT_EQUAL(1, duel.fuyard());  // le premier sorti
  TEST_ASSERT_LESS_THAN(3, (int)duel.attente());
  // Pendant le changement, plus rien ne bouge
  static Arene suivante;
  preparerArene(monde, GRAINE, &a, suivante);
  duel.changerArene(suivante);
  TEST_ASSERT_EQUAL_FLOAT(suivante.arrivees[0].x, duel.voiture(1).x);  // le fuyard devant
  TEST_ASSERT_EQUAL_FLOAT(suivante.arrivees[1].x, duel.voiture(0).x);
}

// Le tank pivote sur place, sans avancer ; collé contre un mur, il s'en écarte pour tourner
void test_tank_pivote() {
  monde.initialiser(GRAINE, true);
  preparerArene(monde, GRAINE, nullptr, arenes[0]);
  const Arene& a = arenes[0];
  duel.commencer(monde, a);
  const float x = duel.voiture(0).x, y = duel.voiture(0).y, angle = duel.voiture(0).angle;
  Commande c[2];
  c[0].volant = 1;
  for (int i = 0; i < 30; i++) duel.actualiser(1 / 60.0f, c);
  TEST_ASSERT_FLOAT_WITHIN(0.05f, 0.5f * ROTATION_TANK, fabsf(remainderf(duel.voiture(0).angle - angle, 6.2831853f)));
  TEST_ASSERT_FLOAT_WITHIN(ECART_PIVOT_MAX, x, duel.voiture(0).x);
  TEST_ASSERT_FLOAT_WITHIN(ECART_PIVOT_MAX, y, duel.voiture(0).y);
  // Le long d'un mur (le plus près possible), dans chaque sens : un tour complet
  int essais = 0;
  for (float py = a.y0() + 20; py < a.y0() + COTE_ARENE - 20; py += 9) {
    float px = a.x0() + 24;
    while (px > a.x0() && !duel.contreDecor(px - 0.25f, py, 0)) px -= 0.25f;
    if (px <= a.x0() || duel.contreDecor(px, py, 0)) continue;
    for (float sens : {-1.0f, 1.0f}) {
      duel.placer(0, px, py, 0);
      duel.placer(1, a.x0() + 100, a.y0() + 100, 0);
      c[0].volant = sens;
      float tourne = 0, avant = 0;
      for (int i = 0; i < 240; i++) {
        duel.actualiser(1 / 60.0f, c);
        tourne += fabsf(remainderf(duel.voiture(0).angle - avant, 6.2831853f));
        avant = duel.voiture(0).angle;
        TEST_ASSERT_FALSE(duel.contreDecor(duel.voiture(0).x, duel.voiture(0).y, duel.voiture(0).angle));
      }
      essais++;
      if (tourne < 6.2831853f) printf("  bloque en y %.0f, sens %.0f : %.1f rad\n", py - a.y0(), sens, tourne);
      TEST_ASSERT_GREATER_THAN(6, (int)tourne);
    }
  }
  TEST_ASSERT_GREATER_THAN(2, essais);
}

// Un tank roule sur les arbres et les cactus et les écrase : la place se libère et les obus passent
void test_ecrasement() {
  int ecrases = 0, liberes = 0;
  monde.initialiser(GRAINE, true);
  for (int n = 0; n < 40; n++) {
    Arene& a = arenes[n & 1];
    preparerArene(monde, GRAINE, n ? &arenes[(n - 1) & 1] : nullptr, a);
    TEST_ASSERT_LESS_THAN(MAX_CHOSES, a.nbChoses);
    for (int k = 0; k < a.nbChoses; k++) {
      const Chose& o = a.choses[k];
      if (!ecrasable(o.type) || a.cellule(o.x, o.y) != ECRASABLE) continue;
      TEST_ASSERT_TRUE(a.libre(o.x, o.y));
      int m;
      while ((m = a.sousLeTank(o.x, o.y, 0)) >= 0) {
        a.ecraser(m, monde);
        ecrases++;
      }
      TEST_ASSERT_TRUE(o.ecrasee);
      liberes += a.cellule(o.x, o.y) == LIBRE;
    }
  }
  TEST_ASSERT_GREATER_THAN(20, ecrases);
  TEST_ASSERT_GREATER_THAN(10, liberes);
  // Un arbre freine
  preparerArene(monde, GRAINE, nullptr, arenes[0]);
  duel.commencer(monde, arenes[0]);
  Commande c[2];
  c[0].gaz = 1;
  for (int i = 0; i < 20; i++) duel.actualiser(1 / 60.0f, c);
  const float avant = duel.voiture(0).vitesseAvant();
  duel.freiner(0);
  TEST_ASSERT_FLOAT_WITHIN(0.5f, avant * ARBRE_RALENTIT, duel.voiture(0).vitesseAvant());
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
  RUN_TEST(test_arrivees_libres_l_une_derriere_l_autre);
  RUN_TEST(test_preparation_en_morceaux);
  RUN_TEST(test_duel_depart_et_conduite);
  RUN_TEST(test_tank_pivote);
  RUN_TEST(test_ecrasement);
  RUN_TEST(test_duel_murs_et_barriere);
  RUN_TEST(test_duel_choc_entre_voitures);
  RUN_TEST(test_canon);
  RUN_TEST(test_obus_eau_et_objets);
  RUN_TEST(test_mines);
  RUN_TEST(test_traces);
  RUN_TEST(test_peu_d_eau_et_d_objets);
  RUN_TEST(test_places_des_bonus);
  RUN_TEST(test_sols_moins_lents);
  RUN_TEST(test_traces_de_pneus);
  RUN_TEST(test_voiture_detruite);
  RUN_TEST(test_bonus);
  RUN_TEST(test_bouclier_et_reparation);
  RUN_TEST(test_remise_sur_la_route);
  RUN_TEST(test_match);
  RUN_TEST(test_duel_pousser);
  RUN_TEST(test_duel_sortie_et_changement);
  RUN_TEST(test_duel_les_deux_sortent);
  return UNITY_END();
}
