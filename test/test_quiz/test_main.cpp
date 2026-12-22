// Tests unitaires de lib/quiz (choix, préparation des questions, tours, scores, classement).
// Sur le Mac : pio test -e native
#include <unity.h>

#include <cstdio>
#include <cstring>

#include "quiz.h"

using namespace quiz;

void setUp() {}
void tearDown() {}

namespace {
const uint8_t TROIS[] = {2, 1, 4};  // joueurs de la table, dans l'ordre du jeu

// JSON de questions "Q1 ?" -> "r1" … numérotées de premier à premier + nb - 1
void jsonQuestions(char* sortie, size_t taille, int premier, int nb) {
  size_t n = snprintf(sortie, taille, "{\"questions\": [");
  for (int i = 0; i < nb; i++)
    n += snprintf(sortie + n, taille - n, "%s{\"question\": \"Q%d ?\", \"reponse\": \"r%d\"}", i ? ", " : "",
                  premier + i, premier + i);
  snprintf(sortie + n, taille - n, "]}");
}

// Verdicts du vérificateur : '1' accepté, '0' refusé
void jsonVerdicts(char* sortie, size_t taille, const char* oks) {
  size_t n = snprintf(sortie, taille, "{\"verdicts\":[");
  for (int i = 0; oks[i]; i++)
    n += snprintf(sortie + n, taille - n, "%s{\"numero\":%d,\"ok\":%s,\"raison\":\"-\"}", i ? "," : "", i + 1,
                  oks[i] == '1' ? "true" : "false");
  snprintf(sortie + n, taille - n, "]}");
}

// Choix complets pour tous les joueurs (thème et niveau par défaut)
void toutChoisir(Partie& p) {
  for (int j = 0; j < p.nbJoueurs(); j++) {
    p.valider(p.joueur(j).numero);
    p.valider(p.joueur(j).numero);
  }
}

// 5 questions acceptées pour chaque joueur
void toutPreparer(Partie& p) {
  char json[2048], verdicts[512];
  Question q[PROPOSEES];
  for (int j; (j = p.aPreparer()) >= 0;) {
    jsonQuestions(json, sizeof(json), j * 10 + 1, 5);
    jsonVerdicts(verdicts, sizeof(verdicts), "11111");
    TEST_ASSERT_EQUAL(5, p.garder(j, q, lireProposees(json, q, PROPOSEES), verdicts));
  }
}
}  // namespace

void test_noms() {
  TEST_ASSERT_EQUAL_STRING("FRANCAIS", nom(FRANCAIS));
  TEST_ASSERT_EQUAL_STRING("ANIMAUX", nom(ANIMAUX));
  TEST_ASSERT_EQUAL_STRING("5 ANS", nom(CINQ_ANS));
  TEST_ASSERT_EQUAL_STRING("ADULTE", nom(ADULTE));
}

void test_choix_chacun_son_tour() {
  Partie p;
  p.commencer(TROIS, 3);
  TEST_ASSERT_TRUE(p.phase() == Partie::Phase::Choix);
  TEST_ASSERT_EQUAL(0, p.choisit());
  TEST_ASSERT_FALSE(p.changer(1, +1));  // pas son tour
  TEST_ASSERT_FALSE(p.valider(4));
  TEST_ASSERT_FALSE(p.choixNiveau());
  TEST_ASSERT_TRUE(p.changer(2, +1));  // MATHS -> ANIMAUX
  TEST_ASSERT_TRUE(p.changer(2, +1));  // -> FRANCAIS (fait le tour)
  TEST_ASSERT_EQUAL(FRANCAIS, p.joueur(0).theme);
  TEST_ASSERT_TRUE(p.valider(2));
  TEST_ASSERT_TRUE(p.choixNiveau());
  TEST_ASSERT_TRUE(p.changer(2, -1));  // 9 ANS -> 5 ANS
  TEST_ASSERT_EQUAL(CINQ_ANS, p.joueur(0).niveau);
  TEST_ASSERT_TRUE(p.valider(2));
  TEST_ASSERT_EQUAL(1, p.choisit());  // joueur suivant (numéro 1)
  TEST_ASSERT_FALSE(p.choixNiveau());
  TEST_ASSERT_EQUAL(1, p.indice(1));
  TEST_ASSERT_EQUAL(-1, p.indice(3));
  p.valider(1);
  p.valider(1);
  p.valider(4);
  TEST_ASSERT_TRUE(p.phase() == Partie::Phase::Choix);
  p.valider(4);
  TEST_ASSERT_TRUE(p.phase() == Partie::Phase::Jeu);
  TEST_ASSERT_EQUAL(-1, p.choisit());
  TEST_ASSERT_FALSE(p.valider(4));  // plus de choix
}

void test_lire_proposees() {
  const char* json = "{\"questions\": [{\"question\": \"Combien font deux plus deux ?\", \"reponse\": \"quatre\"},"
                     "{\"question\": \"\", \"reponse\": \"vide\"},"
                     "{\"question\": \"Sans r\\u00e9ponse ?\", \"reponse\": \"\"},"
                     "{\"question\": \"Quel est le petit du cheval ?\", \"reponse\": \"poulain\"}]}";
  Question q[PROPOSEES];
  TEST_ASSERT_EQUAL(2, lireProposees(json, q, PROPOSEES));  // vides écartées
  TEST_ASSERT_EQUAL_STRING("Combien font deux plus deux ?", q[0].texte);
  TEST_ASSERT_EQUAL_STRING("poulain", q[1].reponse);
  TEST_ASSERT_EQUAL(1, lireProposees(json, q, 1));
  TEST_ASSERT_EQUAL(0, lireProposees("{\"erreur\": 1}", q, PROPOSEES));
  char longue[400];  // question trop longue : écartée
  snprintf(longue, sizeof(longue), "{\"question\": \"%0*d\", \"reponse\": \"x\"}", (int)QUESTION_MAX, 0);
  TEST_ASSERT_EQUAL(0, lireProposees(longue, q, PROPOSEES));
}

void test_texte_verification() {
  Question q[2];
  strcpy(q[0].texte, "Un ?");
  strcpy(q[0].reponse, "un");
  strcpy(q[1].texte, "Deux ?");
  strcpy(q[1].reponse, "deux");
  char t[64];
  texteVerification(q, 2, t, sizeof(t));
  TEST_ASSERT_EQUAL_STRING("1. Un ? -> un\n2. Deux ? -> deux\n", t);
}

void test_preparation_et_verification() {
  Partie p;
  p.commencer(TROIS, 3);
  TEST_ASSERT_EQUAL(-1, p.aPreparer());  // personne n'a encore choisi
  p.valider(2);
  TEST_ASSERT_EQUAL(-1, p.aPreparer());  // niveau pas encore choisi
  p.valider(2);
  TEST_ASSERT_EQUAL(0, p.aPreparer());  // préparé pendant que les autres choisissent

  char json[2048], verdicts[512];
  Question q[PROPOSEES];
  jsonQuestions(json, sizeof(json), 1, 7);
  const int nb = lireProposees(json, q, PROPOSEES);
  TEST_ASSERT_EQUAL(7, nb);
  jsonVerdicts(verdicts, sizeof(verdicts), "1011");  // 3 acceptées, les 3 dernières sans verdict
  TEST_ASSERT_EQUAL(3, p.garder(0, q, nb, verdicts));
  TEST_ASSERT_EQUAL_STRING("Q3 ?", p.joueur(0).questions[1].texte);
  TEST_ASSERT_EQUAL(0, p.aPreparer());  // il en manque encore 2
  char consigne[4096];
  p.consignePreparation(0, consigne, sizeof(consigne));
  TEST_ASSERT_NOT_NULL(strstr(consigne, "Q4 ?"));  // déjà gardée : à ne pas reposer
  TEST_ASSERT_NULL(strstr(consigne, "Q2 ?"));      // refusée : pas citée
  jsonQuestions(json, sizeof(json), 11, 4);
  jsonVerdicts(verdicts, sizeof(verdicts), "1111");
  TEST_ASSERT_EQUAL(2, p.garder(0, q, lireProposees(json, q, PROPOSEES), verdicts));  // 5 au plus
  TEST_ASSERT_EQUAL(5, p.joueur(0).nbQuestions);
  TEST_ASSERT_EQUAL(-1, p.aPreparer());
}

void test_consignes_selon_les_choix() {
  Partie p;
  p.commencer(TROIS, 1);
  p.changer(2, -1);  // MATHS -> FRANCAIS
  p.valider(2);
  p.changer(2, -1);  // 9 ANS -> 5 ANS
  p.valider(2);
  char c[4096];
  p.consignePreparation(0, c, sizeof(c));
  TEST_ASSERT_NOT_NULL(strstr(c, "langue française"));
  TEST_ASSERT_NOT_NULL(strstr(c, "5 ans"));
  TEST_ASSERT_NOT_NULL(strstr(c, "10 questions"));
  TEST_ASSERT_NOT_NULL(strstr(c, "\"questions\""));
  p.consigneVerification(0, c, sizeof(c));
  TEST_ASSERT_NOT_NULL(strstr(c, "5 ans"));
  TEST_ASSERT_NOT_NULL(strstr(c, "\"ok\""));
}

void test_tours_et_scores() {
  Partie p;
  p.commencer(TROIS, 3);
  toutChoisir(p);
  TEST_ASSERT_FALSE(p.prete());
  toutPreparer(p);
  TEST_ASSERT_TRUE(p.prete());
  TEST_ASSERT_EQUAL(0, p.auTour());
  TEST_ASSERT_EQUAL(0, p.numeroQuestion());
  TEST_ASSERT_EQUAL_STRING("Q1 ?", p.question().texte);
  p.repondre(true);
  TEST_ASSERT_EQUAL(1, p.auTour());  // chacun son tour
  TEST_ASSERT_EQUAL_STRING("Q11 ?", p.question().texte);
  p.repondre(false);
  TEST_ASSERT_EQUAL(2, p.auTour());
  p.repondre(true);
  TEST_ASSERT_EQUAL(0, p.auTour());  // question 2 du premier joueur
  TEST_ASSERT_EQUAL(1, p.numeroQuestion());
  TEST_ASSERT_EQUAL_STRING("Q2 ?", p.question().texte);
  for (int i = 0; i < 3 * QUESTIONS - 3; i++) p.repondre(p.auTour() == 0);
  TEST_ASSERT_TRUE(p.phase() == Partie::Phase::Fin);
  TEST_ASSERT_EQUAL(-1, p.auTour());
  TEST_ASSERT_EQUAL(5, p.joueur(0).score);
  TEST_ASSERT_EQUAL(0, p.joueur(1).score);
  TEST_ASSERT_EQUAL(1, p.joueur(2).score);
  TEST_ASSERT_EQUAL(1, p.rang(0));
  TEST_ASSERT_EQUAL(3, p.rang(1));
  TEST_ASSERT_EQUAL(2, p.rang(2));
}

void test_egalite_meme_rang() {
  Partie p;
  p.commencer(TROIS, 2);
  toutChoisir(p);
  toutPreparer(p);
  for (int i = 0; i < 2 * QUESTIONS; i++) p.repondre(true);
  TEST_ASSERT_EQUAL(1, p.rang(0));
  TEST_ASSERT_EQUAL(1, p.rang(1));
}

void test_rien_entendu_une_fois_puis_faux() {
  Partie p;
  p.commencer(TROIS, 2);
  toutChoisir(p);
  toutPreparer(p);
  TEST_ASSERT_TRUE(p.rienEntendu());  // on repose la question
  TEST_ASSERT_EQUAL(0, p.auTour());
  TEST_ASSERT_FALSE(p.rienEntendu());  // la deuxième fois : faux, tour suivant
  TEST_ASSERT_EQUAL(1, p.auTour());
  TEST_ASSERT_EQUAL(0, p.joueur(0).score);
  TEST_ASSERT_TRUE(p.rienEntendu());  // de nouveau une chance pour le joueur suivant
  char t[128];
  p.texteRate(p.joueur(0).questions[0], t, sizeof(t));
  TEST_ASSERT_NOT_NULL(strstr(t, "r1"));
}

void test_texte_question() {
  Partie p;
  p.commencer(TROIS, 2);
  toutChoisir(p);
  toutPreparer(p);
  char t[256];
  p.texteQuestion("bleu", t, sizeof(t));
  TEST_ASSERT_EQUAL_STRING("Joueur bleu, à toi ! Q1 ?", t);
  Partie seul;
  seul.commencer(TROIS, 1);
  toutChoisir(seul);
  toutPreparer(seul);
  seul.texteQuestion("bleu", t, sizeof(t));
  TEST_ASSERT_EQUAL_STRING("Q1 ?", t);  // seul : pas d'annonce
}

void test_consigne_jugement() {
  Partie p;
  p.commencer(TROIS, 1);
  toutChoisir(p);
  toutPreparer(p);
  char c[4096];
  p.consigneJugement(c, sizeof(c));
  TEST_ASSERT_NOT_NULL(strstr(c, "Q1 ?"));
  TEST_ASSERT_NOT_NULL(strstr(c, "r1"));
  TEST_ASSERT_NOT_NULL(strstr(c, "\"verdict\""));
}

void test_lire_verdict() {
  bool juste = false;
  char phrase[64];
  TEST_ASSERT_TRUE(lireVerdict("{\"verdict\": \"JUSTE\", \"phrase\": \"Bravo !\"}", juste, phrase, sizeof(phrase)));
  TEST_ASSERT_TRUE(juste);
  TEST_ASSERT_EQUAL_STRING("Bravo !", phrase);
  TEST_ASSERT_TRUE(lireVerdict("{\"verdict\":\"faux\",\"phrase\":\"Non.\"}", juste, phrase, sizeof(phrase)));
  TEST_ASSERT_FALSE(juste);
  TEST_ASSERT_FALSE(lireVerdict("{\"verdict\":\"PEUT-ETRE\",\"phrase\":\"?\"}", juste, phrase, sizeof(phrase)));
  TEST_ASSERT_FALSE(lireVerdict("{\"verdict\":\"JUSTE\"}", juste, phrase, sizeof(phrase)));  // rien à dire
}

void test_rejouer_garde_les_choix() {
  Partie p;
  p.commencer(TROIS, 2);
  p.changer(2, +1);  // ANIMAUX
  toutChoisir(p);
  toutPreparer(p);
  for (int i = 0; i < 2 * QUESTIONS; i++) p.repondre(true);
  p.rejouer();
  TEST_ASSERT_TRUE(p.phase() == Partie::Phase::Jeu);
  TEST_ASSERT_EQUAL(ANIMAUX, p.joueur(0).theme);
  TEST_ASSERT_EQUAL(0, p.joueur(0).score);
  TEST_ASSERT_EQUAL(0, p.joueur(0).nbQuestions);
  TEST_ASSERT_EQUAL(0, p.auTour());
  TEST_ASSERT_FALSE(p.prete());
  TEST_ASSERT_EQUAL(0, p.aPreparer());
  char c[4096];
  p.consignePreparation(0, c, sizeof(c));
  TEST_ASSERT_NOT_NULL(strstr(c, "Q1 ?"));  // partie d'avant : à ne pas reposer
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_noms);
  RUN_TEST(test_choix_chacun_son_tour);
  RUN_TEST(test_lire_proposees);
  RUN_TEST(test_texte_verification);
  RUN_TEST(test_preparation_et_verification);
  RUN_TEST(test_consignes_selon_les_choix);
  RUN_TEST(test_tours_et_scores);
  RUN_TEST(test_egalite_meme_rang);
  RUN_TEST(test_rien_entendu_une_fois_puis_faux);
  RUN_TEST(test_texte_question);
  RUN_TEST(test_consigne_jugement);
  RUN_TEST(test_lire_verdict);
  RUN_TEST(test_rejouer_garde_les_choix);
  return UNITY_END();
}
