// Tests unitaires de lib/quiz (choix, préparation des questions, tours, scores, classement).
// Sur le Mac : pio test -e native
#include <unity.h>

#include <cstdio>
#include <cstring>
#include <memory>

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

// Choix complets pour tous les joueurs (premier prénom libre, thème et niveau par défaut)
void toutChoisir(Partie& p) {
  for (int j = 0; j < p.nbJoueurs(); j++)
    while (p.choisit() == j) p.valider(p.joueur(j).numero);  // prénom (si liste), thème, niveau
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
  // une phrase sans point d'interrogation n'est pas une question : écartée
  const char* sansQuestion = "{\"questions\": [{\"question\": \"Les oiseaux chantent.\", \"reponse\": \"oiseaux\"},"
                             "{\"question\": \"Dans la phrase : Le chat dort. Quel est le verbe ?\", \"reponse\": \"dort\"}]}";
  TEST_ASSERT_EQUAL(1, lireProposees(sansQuestion, q, PROPOSEES));
  TEST_ASSERT_EQUAL_STRING("dort", q[0].reponse);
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
  p.texteQuestion("Joueur bleu", t, sizeof(t));
  TEST_ASSERT_EQUAL_STRING("Joueur bleu, à toi ! Q1 ?", t);
  p.texteQuestion("Alice", t, sizeof(t));
  TEST_ASSERT_EQUAL_STRING("Alice, à toi ! Q1 ?", t);
  Partie seul;
  seul.commencer(TROIS, 1);
  toutChoisir(seul);
  toutPreparer(seul);
  seul.texteQuestion("Joueur bleu", t, sizeof(t));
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
  // La phrase commence par le verdict, avant la bonne réponse ; bêtises et « je ne sais pas » prévues
  TEST_ASSERT_NOT_NULL(strstr(c, "encourages toujours"));
  TEST_ASSERT_NOT_NULL(strstr(c, "« Bravo ! »"));
  TEST_ASSERT_NOT_NULL(strstr(c, "« Félicitations ! »"));
  TEST_ASSERT_NOT_NULL(strstr(c, "« Bonne réponse ! »"));
  TEST_ASSERT_NOT_NULL(strstr(c, "commence toujours par « Faux ! »"));
  TEST_ASSERT_NOT_NULL(strstr(c, "bêtise"));
  TEST_ASSERT_NOT_NULL(strstr(c, "ne sait pas"));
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

// --- Prénoms des joueurs (liste lue sur la carte SD) ---
void test_lire_noms() {
  Noms n;
  lireNoms("# la famille\nAlice\n  Bob  \n\nÉmilie\r\nTrop-long-prenom-qui-depasse-la-place\n", n);
  TEST_ASSERT_EQUAL(3, n.nb);
  TEST_ASSERT_EQUAL_STRING("Alice", n.noms[0]);
  TEST_ASSERT_EQUAL_STRING("Bob", n.noms[1]);
  TEST_ASSERT_EQUAL_STRING("Émilie", n.noms[2]);  // accents gardés : c'est la voix qui les dit
  char beaucoup[600] = "";
  for (int i = 0; i < 2 * MAX_NOMS; i++) strcat(beaucoup, "Nom\n");
  lireNoms(beaucoup, n);
  TEST_ASSERT_EQUAL(MAX_NOMS, n.nb);
  lireNoms("", n);
  TEST_ASSERT_EQUAL(0, n.nb);
}

Noms deuxNoms() {
  Noms n;
  lireNoms("Alice\nBob\n", n);
  return n;
}

void test_choix_du_prenom() {
  const Noms noms = deuxNoms();
  Partie p;
  p.definirNoms(&noms);
  p.commencer(TROIS, 2);
  TEST_ASSERT_TRUE(p.choixNom());  // d'abord « qui es-tu ? »
  TEST_ASSERT_FALSE(p.choixNiveau());
  TEST_ASSERT_EQUAL_STRING("Alice", p.nomJoueur(0));  // premier libre au départ
  TEST_ASSERT_TRUE(p.changer(2, +1));
  TEST_ASSERT_EQUAL_STRING("Bob", p.nomJoueur(0));
  TEST_ASSERT_TRUE(p.changer(2, +1));
  TEST_ASSERT_NULL(p.nomJoueur(0));  // invité : on dira « Joueur bleu »
  TEST_ASSERT_TRUE(p.changer(2, +1));
  TEST_ASSERT_EQUAL_STRING("Alice", p.nomJoueur(0));  // fait le tour
  TEST_ASSERT_TRUE(p.changer(2, -1));
  TEST_ASSERT_TRUE(p.changer(2, -1));
  TEST_ASSERT_EQUAL_STRING("Bob", p.nomJoueur(0));
  TEST_ASSERT_TRUE(p.valider(2));
  TEST_ASSERT_FALSE(p.choixNom());  // puis la thématique, puis le niveau
  TEST_ASSERT_FALSE(p.choixNiveau());
  TEST_ASSERT_TRUE(p.valider(2));
  TEST_ASSERT_TRUE(p.choixNiveau());
  TEST_ASSERT_TRUE(p.valider(2));
  TEST_ASSERT_EQUAL(1, p.choisit());
  TEST_ASSERT_TRUE(p.choixNom());  // le joueur suivant commence par son prénom
  TEST_ASSERT_EQUAL_STRING("Alice", p.nomJoueur(1));  // Bob est déjà pris
  TEST_ASSERT_TRUE(p.changer(1, +1));
  TEST_ASSERT_NULL(p.nomJoueur(1));  // Bob sauté : seulement Alice ou invité
  TEST_ASSERT_TRUE(p.changer(1, +1));
  TEST_ASSERT_EQUAL_STRING("Alice", p.nomJoueur(1));
}

void test_invites_a_plusieurs_et_sans_liste() {
  const Noms noms = deuxNoms();
  Partie p;
  p.definirNoms(&noms);
  p.commencer(TROIS, 2);
  p.changer(2, +1);
  p.changer(2, +1);  // invité
  p.valider(2);
  p.valider(2);
  p.valider(2);
  p.changer(1, +1);
  p.changer(1, +1);  // Alice -> Bob -> invité : deux invités possibles ensemble
  TEST_ASSERT_NULL(p.nomJoueur(0));
  TEST_ASSERT_NULL(p.nomJoueur(1));
  Noms vide;
  Partie sans;
  sans.definirNoms(&vide);  // liste vide : pas d'étape prénom
  sans.commencer(TROIS, 1);
  TEST_ASSERT_FALSE(sans.choixNom());
  TEST_ASSERT_NULL(sans.nomJoueur(0));
}

void test_prenom_au_juge_et_apres_rejouer() {
  const Noms noms = deuxNoms();
  Partie p;
  p.definirNoms(&noms);
  p.commencer(TROIS, 1);
  toutChoisir(p);  // Alice (premier libre)
  toutPreparer(p);
  char c[4096];
  p.consigneJugement(c, sizeof(c));
  TEST_ASSERT_NOT_NULL(strstr(c, "Alice"));
  for (int i = 0; i < QUESTIONS; i++) p.repondre(true);
  p.rejouer();
  TEST_ASSERT_EQUAL_STRING("Alice", p.nomJoueur(0));
  Partie sans;
  sans.commencer(TROIS, 1);
  toutChoisir(sans);
  toutPreparer(sans);
  sans.consigneJugement(c, sizeof(c));
  TEST_ASSERT_NULL(strstr(c, "s'appelle"));
}

// Maths : multiplications de base à un chiffre pour 9 ans et adulte, pas pour 5 ans ni hors maths
void test_multiplications_en_maths() {
  char c[4096];
  Partie neuf;  // MATHS, 9 ANS par défaut
  neuf.commencer(TROIS, 1);
  toutChoisir(neuf);
  neuf.consignePreparation(0, c, sizeof(c));
  TEST_ASSERT_NOT_NULL(strstr(c, "multiplications"));
  TEST_ASSERT_NOT_NULL(strstr(c, "jusqu'à 9 fois 9"));  // difficiles : jusqu'au bout des tables
  TEST_ASSERT_NOT_NULL(strstr(c, "deux nombres entre 6 et 9"));
  TEST_ASSERT_NOT_NULL(strstr(c, "au moins deux multiplications"));
  Partie adulte;
  adulte.commencer(TROIS, 1);
  adulte.valider(2);
  adulte.changer(2, +1);  // 9 ANS -> ADULTE
  adulte.valider(2);
  adulte.consignePreparation(0, c, sizeof(c));
  TEST_ASSERT_NOT_NULL(strstr(c, "multiplications"));
  Partie petit;
  petit.commencer(TROIS, 1);
  petit.valider(2);
  petit.changer(2, -1);  // 5 ANS
  petit.valider(2);
  petit.consignePreparation(0, c, sizeof(c));
  TEST_ASSERT_NULL(strstr(c, "multiplications"));
  Partie animaux;
  animaux.commencer(TROIS, 1);
  animaux.changer(2, +1);  // ANIMAUX
  toutChoisir(animaux);
  animaux.consignePreparation(0, c, sizeof(c));
  TEST_ASSERT_NULL(strstr(c, "multiplications"));
}

// Français : sujet, verbe, complément pour 9 ans et adulte seulement
void test_grammaire_en_francais() {
  char c[4096];
  Partie neuf;
  neuf.commencer(TROIS, 1);
  neuf.changer(2, -1);  // MATHS -> FRANCAIS
  toutChoisir(neuf);    // 9 ANS
  neuf.consignePreparation(0, c, sizeof(c));
  TEST_ASSERT_NOT_NULL(strstr(c, "sujet, le verbe ou le complément"));
  TEST_ASSERT_NOT_NULL(strstr(c, "Dans la phrase : Le chat mange la souris. Quel est le sujet ?"));
  neuf.consigneVerification(0, c, sizeof(c));
  TEST_ASSERT_NOT_NULL(strstr(c, "vraie question"));
  Partie petit;
  petit.commencer(TROIS, 1);
  petit.changer(2, -1);
  petit.valider(2);
  petit.changer(2, -1);  // 5 ANS
  petit.valider(2);
  petit.consignePreparation(0, c, sizeof(c));
  TEST_ASSERT_NULL(strstr(c, "sujet, le verbe ou le complément"));
  Partie maths;
  maths.commencer(TROIS, 1);
  toutChoisir(maths);
  maths.consignePreparation(0, c, sizeof(c));
  TEST_ASSERT_NULL(strstr(c, "sujet, le verbe ou le complément"));
}

// Verdict faux (bêtise, « je ne sais pas » compris) : toujours « Faux ! » d'abord
void test_faux_toujours_en_premier() {
  Partie p;
  p.commencer(TROIS, 1);
  toutChoisir(p);
  toutPreparer(p);
  char c[4096];
  p.consigneJugement(c, sizeof(c));
  TEST_ASSERT_NOT_NULL(strstr(c, "même pour une bêtise ou un « je ne sais pas »"));
  TEST_ASSERT_NOT_NULL(strstr(c, "pas une vraie réponse"));
  TEST_ASSERT_NOT_NULL(strstr(c, "répète toute la phrase"));
  TEST_ASSERT_NOT_NULL(strstr(c, "tient bien à table"));
}

// --- Mémoire des questions déjà posées (une par thème et par âge, gardée sur la carte SD) ---
void test_historique_lecture_ecriture() {
  auto h = std::make_unique<Historique>();
  h->lire("Quel est le pluriel de cheval ?\n\n  Combien font deux et deux ?  \r\n");
  TEST_ASSERT_EQUAL(2, h->nombre());
  TEST_ASSERT_EQUAL_STRING("Combien font deux et deux ?", h->question(1));
  char texte[512];
  TEST_ASSERT_TRUE(h->ecrire(texte, sizeof(texte)) > 0);
  auto autre = std::make_unique<Historique>();
  autre->lire(texte);
  TEST_ASSERT_EQUAL(2, autre->nombre());
  TEST_ASSERT_EQUAL_STRING("Quel est le pluriel de cheval ?", autre->question(0));
}

void test_historique_reconnait_la_meme_question() {
  auto h = std::make_unique<Historique>();
  h->ajouter("Quel est le pluriel de cheval ?");
  TEST_ASSERT_TRUE(h->contient("quel est le pluriel de « cheval » ?"));  // casse, guillemets, espaces
  TEST_ASSERT_TRUE(h->contient("Quel est le pluriel de cheval"));
  h->ajouter("Quel est le féminin de roi ?");
  TEST_ASSERT_TRUE(h->contient("QUEL EST LE FEMININ DE ROI ?"));  // accents
  TEST_ASSERT_FALSE(h->contient("Quel est le pluriel de cheveu ?"));
  h->ajouter("quel est le pluriel de cheval");  // déjà là : pas de doublon
  TEST_ASSERT_EQUAL(2, h->nombre());
}

void test_historique_garde_les_plus_recentes() {
  auto h = std::make_unique<Historique>();
  char q[64];
  for (int i = 0; i < HISTORIQUE_MAX + 5; i++) {
    snprintf(q, sizeof(q), "Question numero %d ?", i);
    h->ajouter(q);
  }
  TEST_ASSERT_EQUAL(HISTORIQUE_MAX, h->nombre());
  TEST_ASSERT_FALSE(h->contient("Question numero 0 ?"));  // la plus ancienne a disparu
  TEST_ASSERT_TRUE(h->contient("Question numero 64 ?"));
  char court[100];  // tampon trop petit : les plus anciennes sont abandonnées, pas les récentes
  TEST_ASSERT_TRUE(h->ecrire(court, sizeof(court)) > 0);
  auto relu = std::make_unique<Historique>();
  relu->lire(court);
  TEST_ASSERT_TRUE(relu->nombre() > 0 && relu->nombre() < HISTORIQUE_MAX);
  TEST_ASSERT_TRUE(relu->contient("Question numero 64 ?"));
  TEST_ASSERT_FALSE(relu->contient("Question numero 5 ?"));
}

void test_ecarter_les_questions_deja_posees() {
  auto h = std::make_unique<Historique>();
  h->ajouter("Q2 ?");
  Question q[PROPOSEES];
  const char* json = "{\"questions\": [{\"question\": \"Q1 ?\", \"reponse\": \"r1\"},"
                     "{\"question\": \"Q2 ?\", \"reponse\": \"r2\"},"
                     "{\"question\": \"Q3 ?\", \"reponse\": \"r3\"}]}";
  int nb = lireProposees(json, q, PROPOSEES);
  nb = ecarterDejaPosees(q, nb, *h);
  TEST_ASSERT_EQUAL(2, nb);
  TEST_ASSERT_EQUAL_STRING("Q1 ?", q[0].texte);
  TEST_ASSERT_EQUAL_STRING("Q3 ?", q[1].texte);  // Q2 retirée, l'ordre est gardé
  TEST_ASSERT_EQUAL_STRING("r3", q[1].reponse);
}

void test_consigne_avec_historique() {
  auto h = std::make_unique<Historique>();
  h->ajouter("Question ancienne ?");
  Partie p;
  p.commencer(TROIS, 1);
  toutChoisir(p);
  char c[4096];
  p.consignePreparation(0, c, sizeof(c));
  TEST_ASSERT_NULL(strstr(c, "Question ancienne ?"));
  p.consignePreparation(0, c, sizeof(c), h.get());
  TEST_ASSERT_NOT_NULL(strstr(c, "Question ancienne ?"));
  TEST_ASSERT_NOT_NULL(strstr(c, "ne pas reposer"));
  TEST_ASSERT_NOT_NULL(strstr(c, "\"questions\""));  // la demande de JSON reste entière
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
  RUN_TEST(test_multiplications_en_maths);
  RUN_TEST(test_grammaire_en_francais);
  RUN_TEST(test_faux_toujours_en_premier);
  RUN_TEST(test_historique_lecture_ecriture);
  RUN_TEST(test_historique_reconnait_la_meme_question);
  RUN_TEST(test_historique_garde_les_plus_recentes);
  RUN_TEST(test_ecarter_les_questions_deja_posees);
  RUN_TEST(test_consigne_avec_historique);
  RUN_TEST(test_lire_noms);
  RUN_TEST(test_choix_du_prenom);
  RUN_TEST(test_invites_a_plusieurs_et_sans_liste);
  RUN_TEST(test_prenom_au_juge_et_apres_rejouer);
  return UNITY_END();
}
