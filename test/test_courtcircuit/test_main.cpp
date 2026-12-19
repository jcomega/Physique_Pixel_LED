// Tests des règles de Court-Circuit (pio test -e native)
#include <unity.h>

#include <cstdio>
#include <cstdlib>

#include "partie.h"
#include "robot.h"
#include "synthese.h"

using namespace courtcircuit;

void setUp() {}
void tearDown() {}

namespace {
constexpr float DT = 1 / 60.0f;
Partie partie;

// Grille vide sauf un bug isolé en haut à droite du fond (pour que la partie ne soit pas gagnée)
void vider() {
  partie.commencer(1, 1, 0);
  for (int r = 0; r < RANGEES; r++)
    for (int c = 0; c < COLONNES; c++) partie.poserCellule(c, r, Cellule());
  partie.poserCellule(COLONNES - 1, RANGEES - 1, {Type::BUG, 2, Lien::SEUL});
}
void piece(int colonne, int orientation, int a, int b, bool eclair = false) {
  Piece p;
  p.colonne = colonne;
  p.rangee = 1;
  p.orientation = (uint8_t)orientation;
  p.couleurs[0] = (uint8_t)a;
  p.couleurs[1] = (uint8_t)b;
  p.eclair = eclair;
  partie.fixerPiece(p);
}
// Jusqu'à la pièce suivante (ou la fin)
void laisserFinir() {
  const uint32_t n = partie.pieces();
  for (int i = 0; i < 3000 && partie.pieces() == n && !partie.finie(); i++) partie.actualiser(DT);
}
Cellule led(int couleur) { return {Type::LED, (uint8_t)couleur, Lien::SEUL}; }
constexpr int FOND = RANGEES - 1;
}  // namespace

void test_bugs_au_depart() {
  for (int niveau = 1; niveau <= NIVEAU_MAX; niveau++)
    for (uint32_t g = 0; g < 20; g++) {
      partie.commencer(g, niveau, 0);
      TEST_ASSERT_EQUAL(Partie::nombreBugs(niveau), partie.bugs());
      TEST_ASSERT_EQUAL((int)Etat::CHUTE, (int)partie.etat());
      int total = 0;
      for (int k = 0; k < NB_COULEURS; k++) total += partie.bugs(k);
      TEST_ASSERT_EQUAL(partie.bugs(), total);
      // Jamais 3 bugs de même couleur à la suite, et le haut est libre
      for (int r = 0; r < RANGEES; r++)
        for (int c = 0; c < COLONNES; c++) {
          const Cellule& x = partie.cellule(c, r);
          if (x.type != Type::BUG) continue;
          TEST_ASSERT_GREATER_OR_EQUAL(RANGEES - 12, r);
          auto pareil = [&](int a, int b) {
            return a < COLONNES && b < RANGEES && partie.cellule(a, b).type == Type::BUG && partie.cellule(a, b).couleur == x.couleur;
          };
          TEST_ASSERT_FALSE(pareil(c + 1, r) && pareil(c + 2, r));
          TEST_ASSERT_FALSE(pareil(c, r + 1) && pareil(c, r + 2));
        }
    }
}

void test_meme_graine() {
  static Partie autre;
  partie.commencer(77, 8, 1);
  autre.commencer(77, 8, 1);
  for (int n = 0; n < 12; n++) {
    TEST_ASSERT_EQUAL(partie.piece().couleurs[0], autre.piece().couleurs[0]);
    TEST_ASSERT_EQUAL(partie.suivante().couleurs[1], autre.suivante().couleurs[1]);
    partie.action(Action::LACHER);
    autre.action(Action::LACHER);
    for (int i = 0; i < 120; i++) partie.actualiser(DT), autre.actualiser(DT);
  }
}

void test_rotation() {
  vider();
  piece(3, 0, 0, 1);
  partie.action(Action::DROITE);
  TEST_ASSERT_EQUAL(4, partie.piece().colonne);
  // 4 quarts de tour : retour au départ ; à droite, la moitié gauche passe en haut
  int c, r;
  partie.action(Action::TOURNER);
  partie.piece().moitie(0, c, r);
  TEST_ASSERT_EQUAL(0, r);
  partie.piece().moitie(1, c, r);
  TEST_ASSERT_EQUAL(1, r);
  TEST_ASSERT_EQUAL((int)Lien::BAS, (int)partie.piece().lien(0));
  for (int k = 0; k < 3; k++) partie.action(Action::TOURNER);
  TEST_ASSERT_EQUAL(0, partie.piece().orientation);
  partie.action(Action::TOURNER_INVERSE);
  TEST_ASSERT_EQUAL(3, partie.piece().orientation);
  // Debout contre le bord droit : se couche d'un cran à gauche
  for (int k = 0; k < 9; k++) partie.action(Action::DROITE);
  TEST_ASSERT_EQUAL(COLONNES - 1, partie.piece().colonne);
  partie.action(Action::TOURNER);
  TEST_ASSERT_EQUAL(COLONNES - 2, partie.piece().colonne);
  TEST_ASSERT_TRUE(partie.tient(partie.piece()));
}

void test_alignement_en_colonne() {
  vider();
  partie.poserCellule(2, FOND, {Type::BUG, 0, Lien::SEUL});
  partie.poserCellule(2, FOND - 1, {Type::BUG, 0, Lien::SEUL});
  piece(2, 1, 0, 0);
  partie.action(Action::LACHER);
  TEST_ASSERT_EQUAL((int)Etat::GRILLADE, (int)partie.etat());
  TEST_ASSERT_TRUE(partie.grillee(2, FOND));
  laisserFinir();
  TEST_ASSERT_EQUAL(1, partie.bugs());
  for (int k = 0; k < 4; k++) TEST_ASSERT_EQUAL((int)Type::VIDE, (int)partie.cellule(2, FOND - k).type);
  TEST_ASSERT_EQUAL(4, partie.charge());
  TEST_ASSERT_EQUAL(2 * 50 + 2 * 10, partie.score());
  TEST_ASSERT_EQUAL(0, partie.prendreAttaque());
}

void test_trois_ne_suffisent_pas() {
  vider();
  partie.poserCellule(2, FOND, led(0));
  piece(2, 1, 0, 0);
  partie.action(Action::LACHER);
  laisserFinir();
  for (int k = 0; k < 3; k++) TEST_ASSERT_EQUAL((int)Type::LED, (int)partie.cellule(2, FOND - k).type);
}

void test_chute_moitie_seule_et_paire() {
  vider();
  // 3 cases 0 au fond ; la paire couchée pose son 0 à côté : l'autre moitié (1) reste puis tombe
  for (int c = 0; c < 3; c++) partie.poserCellule(c, FOND, led(0));
  partie.poserCellule(4, FOND, led(1));
  piece(3, 1, 1, 0);  // debout : 1 en haut, 0 en bas
  partie.action(Action::LACHER);
  laisserFinir();
  TEST_ASSERT_EQUAL((int)Type::LED, (int)partie.cellule(3, FOND).type);
  TEST_ASSERT_EQUAL(1, partie.cellule(3, FOND).couleur);
  TEST_ASSERT_EQUAL((int)Lien::SEUL, (int)partie.cellule(3, FOND).lien);
  // Une paire couchée à moitié soutenue ne tombe pas
  piece(4, 0, 2, 1);
  partie.action(Action::LACHER);
  laisserFinir();
  TEST_ASSERT_EQUAL((int)Type::LED, (int)partie.cellule(5, FOND - 1).type);
  TEST_ASSERT_EQUAL((int)Type::VIDE, (int)partie.cellule(5, FOND).type);
}

void test_chaine_et_attaque() {
  vider();
  // Les 0 du fond grillent ; le 1 au-dessus tombe et complète une ligne de 1
  for (int c = 0; c < 3; c++) partie.poserCellule(c, FOND, led(0));
  for (int c = 4; c < 7; c++) partie.poserCellule(c, FOND, led(1));
  piece(3, 1, 1, 0);
  partie.action(Action::LACHER);
  uint16_t evt = 0;
  const uint32_t n = partie.pieces();
  for (int i = 0; i < 3000 && partie.pieces() == n; i++) partie.actualiser(DT), evt |= partie.prendreEvenements();
  TEST_ASSERT_TRUE(evt & EVT_CHAINE);
  for (int c = 0; c < 7; c++) TEST_ASSERT_EQUAL((int)Type::VIDE, (int)partie.cellule(c, FOND).type);
  TEST_ASSERT_EQUAL(2, partie.prendreAttaque());
  TEST_ASSERT_EQUAL(0, partie.prendreAttaque());
  TEST_ASSERT_EQUAL(4 * 10 + 4 * 10 * 2, partie.score());
}

void test_resistances() {
  vider();
  partie.recevoir(3);
  piece(0, 0, 0, 1);
  partie.action(Action::LACHER);
  laisserFinir();
  int n = 0;
  for (int r = 0; r < RANGEES; r++)
    for (int c = 0; c < COLONNES; c++) {
      if (partie.cellule(c, r).type != Type::RESISTANCE) continue;
      n++;
      TEST_ASSERT_TRUE(r == FOND || partie.cellule(c, r + 1).type != Type::VIDE);  // posée
    }
  TEST_ASSERT_EQUAL(3, n);
  TEST_ASSERT_EQUAL(0, partie.enAttente());
  // 4 résistances alignées ne grillent pas ; à côté d'un alignement, si
  vider();
  for (int c = 0; c < 5; c++) partie.poserCellule(c, FOND, {Type::RESISTANCE, 0, Lien::SEUL});
  for (int r = 1; r < 3; r++) partie.poserCellule(5, FOND + 1 - r, led(0));
  piece(5, 1, 0, 0);
  partie.action(Action::LACHER);
  laisserFinir();
  TEST_ASSERT_EQUAL((int)Type::VIDE, (int)partie.cellule(4, FOND).type);
  TEST_ASSERT_EQUAL((int)Type::RESISTANCE, (int)partie.cellule(3, FOND).type);
}

void test_eclair() {
  vider();
  for (int c = 1; c < 6; c++) partie.poserCellule(c, FOND, {Type::BUG, (uint8_t)(c % 3), Lien::SEUL});
  piece(2, 0, 0, 0, true);
  partie.action(Action::LACHER);
  TEST_ASSERT_TRUE(partie.prendreEvenements() & EVT_ECLAIR);
  laisserFinir();
  for (int c = 1; c < 5; c++) TEST_ASSERT_EQUAL((int)Type::VIDE, (int)partie.cellule(c, FOND).type);
  TEST_ASSERT_EQUAL((int)Type::BUG, (int)partie.cellule(5, FOND).type);
  TEST_ASSERT_EQUAL(0, partie.charge());  // l'éclair ne recharge pas le condensateur
}

void test_gagne_et_perdu() {
  vider();
  for (int k = 0; k < 2; k++) partie.poserCellule(COLONNES - 1, FOND - 1 - k, led(2));
  piece(COLONNES - 1, 1, 0, 2);
  partie.action(Action::LACHER);
  laisserFinir();
  TEST_ASSERT_EQUAL((int)Etat::GAGNE, (int)partie.etat());
  // Tout lâcher au milieu sans jouer : perdu
  partie.commencer(5, 3, 0);
  for (int i = 0; i < 20000 && !partie.finie(); i++) {
    partie.action(Action::LACHER);
    partie.actualiser(DT);
  }
  TEST_ASSERT_EQUAL((int)Etat::PERDU, (int)partie.etat());
}

void test_repetition_et_chute_rapide() {
  vider();
  piece(0, 0, 0, 1);
  partie.action(Action::DROITE);
  partie.maintenir(false, true, 0);
  for (int i = 0; i < 10; i++) partie.actualiser(DT);  // 0,17 s : pas encore de répétition
  TEST_ASSERT_EQUAL(1, partie.piece().colonne);
  for (int i = 0; i < 60; i++) partie.actualiser(DT);
  TEST_ASSERT_EQUAL(COLONNES - 2, partie.piece().colonne);
  // Bas tenue : au fond en moins d'une seconde ; la pièce suivante attend qu'on la relâche
  partie.maintenir(false, false, 1);
  const uint32_t n = partie.pieces();
  for (int i = 0; i < 60; i++) partie.actualiser(DT);
  TEST_ASSERT_EQUAL(n + 1, partie.pieces());
  TEST_ASSERT_LESS_THAN(3, partie.piece().rangee);
}

// Joystick : vitesse proportionnelle, et la pièce arrivée en bas reste déplaçable 0,3 s
void test_descente_progressive() {
  const float poussees[2] = {0.2f, 0.6f};  // 5 et 15 rangées par seconde
  int descendues[2];
  for (int k = 0; k < 2; k++) {
    vider();
    piece(0, 0, 0, 1);
    partie.maintenir(false, false, poussees[k]);
    for (int i = 0; i < 48; i++) partie.actualiser(DT);  // 0,8 s
    descendues[k] = partie.piece().rangee - 1;
  }
  TEST_ASSERT_INT_WITHIN(1, 4, descendues[0]);
  TEST_ASSERT_INT_WITHIN(1, 12, descendues[1]);
  vider();
  piece(0, 0, 0, 1);
  Piece p = partie.piece();
  p.rangee = FOND;
  partie.fixerPiece(p);
  const uint32_t n = partie.pieces();
  partie.maintenir(false, false, 0.6f);
  for (int i = 0; i < 12; i++) partie.actualiser(DT);  // 0,2 s : pas encore posée
  TEST_ASSERT_EQUAL(n, partie.pieces());
  for (int i = 0; i < 12; i++) partie.actualiser(DT);
  TEST_ASSERT_EQUAL(n + 1, partie.pieces());
}

// Des parties entières jouées par le robot : règles toujours respectées, niveaux gagnables
void test_robot() {
  int gagnees[3] = {}, infinies = 0;
  const int niveaux[3] = {1, 8, 15};
  for (int n = 0; n < 3; n++) {
    float duree = 0;
    uint32_t eclairs = 0, attaques = 0;
    for (uint32_t g = 1; g <= 40; g++) {
      Robot robot;
      partie.commencer(g * 131, niveaux[n], 1);
      for (int i = 0; i < 60 * 60 * 15 && !partie.finie(); i++) {
        robot.jouer(partie, DT);
        partie.actualiser(DT);
        duree += DT;
        const uint16_t e = partie.prendreEvenements();
        eclairs += (e & EVT_ECLAIR) != 0;
        attaques += partie.prendreAttaque() > 0;
        int bugs = 0;
        for (int k = 0; k < NB_COULEURS; k++) bugs += partie.bugs(k);
        TEST_ASSERT_EQUAL(partie.bugs(), bugs);
        // Chaque paire a bien ses deux moitiés
        for (int r = 0; r < RANGEES; r++)
          for (int c = 0; c < COLONNES; c++) {
            const Lien l = partie.cellule(c, r).lien;
            if (l == Lien::DROITE) TEST_ASSERT_EQUAL((int)Lien::GAUCHE, (int)partie.cellule(c + 1, r).lien);
            if (l == Lien::BAS) TEST_ASSERT_EQUAL((int)Lien::HAUT, (int)partie.cellule(c, r + 1).lien);
          }
      }
      infinies += !partie.finie();  // le robot tourne parfois longtemps en rond, sans perdre
      gagnees[n] += partie.etat() == Etat::GAGNE;
    }
    printf("niveau %d : robot gagne %d/40, %.0f s par partie, %.1f eclairs, %.1f attaques\n", niveaux[n], gagnees[n],
           duree / 40, eclairs / 40.0f, attaques / 40.0f);
  }
  TEST_ASSERT_GREATER_THAN(35, gagnees[0]);
  TEST_ASSERT_LESS_THAN(5, infinies);
}

// Chaque son tient dans la taille annoncée, s'entend, ne sature pas et finit sans claquement
void test_sons() {
  static int16_t tampon[FREQUENCE_SONS * 40];
  for (int s = 0; s < (int)Effet::NB; s++) {
    const uint32_t n = tramesSon((Effet)s);
    TEST_ASSERT_GREATER_THAN(100, n);
    TEST_ASSERT_LESS_THAN(sizeof(tampon) / 2 - 100, n);
    for (int k = 0; k < 100; k++) tampon[n + k] = 12345;
    synthetiser((Effet)s, tampon);
    for (int k = 0; k < 100; k++) TEST_ASSERT_EQUAL(12345, tampon[n + k]);
    int crete = 0;
    for (uint32_t i = 0; i < n; i++) crete = abs(tampon[i]) > crete ? abs(tampon[i]) : crete;
    TEST_ASSERT_GREATER_THAN(6000, crete);
    TEST_ASSERT_LESS_THAN(32767, crete);
    TEST_ASSERT_LESS_THAN(2500, abs(tampon[n - 1]));
  }
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_bugs_au_depart);
  RUN_TEST(test_meme_graine);
  RUN_TEST(test_rotation);
  RUN_TEST(test_alignement_en_colonne);
  RUN_TEST(test_trois_ne_suffisent_pas);
  RUN_TEST(test_chute_moitie_seule_et_paire);
  RUN_TEST(test_chaine_et_attaque);
  RUN_TEST(test_resistances);
  RUN_TEST(test_eclair);
  RUN_TEST(test_gagne_et_perdu);
  RUN_TEST(test_repetition_et_chute_rapide);
  RUN_TEST(test_descente_progressive);
  RUN_TEST(test_robot);
  RUN_TEST(test_sons);
  return UNITY_END();
}
