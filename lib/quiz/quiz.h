#pragma once
// QUIZ (étape 17 de PLAN.md) : logique du quiz parlé. C++ pur, sans allocation : testé sur le Mac
// (pio test -e native). Le jeu (src/jeux/quiz/) fait les appels à Mistral (noyau/mistral.h) avec les
// consignes préparées ici, et lit les réponses JSON avec les fonctions d'ici.
//
// Déroulement : 1 à 4 joueurs. Chacun à son tour choisit sa thématique puis son niveau (flèches,
// Valider). Pour chaque joueur, l'IA propose 10 questions, un second appel les vérifie, les 5 premières
// acceptées sont gardées (une nouvelle série est demandée s'il en manque). Puis chacun son tour (question 1
// de chaque joueur, puis question 2…) : la question est dite, la réponse parlée est jugée par l'IA.
// Rien entendu : la question est reposée une fois, puis elle compte comme fausse.
#include <cstddef>
#include <cstdint>

namespace quiz {

enum Theme : uint8_t { FRANCAIS, MATHS, ANIMAUX, NB_THEMES };
enum Niveau : uint8_t { CINQ_ANS, NEUF_ANS, ADULTE, NB_NIVEAUX };
const char* nom(Theme theme);    // pour l'écran, sans accent : "FRANCAIS"
const char* nom(Niveau niveau);  // "5 ANS", "9 ANS", "ADULTE"

constexpr int MAX_JOUEURS = 4;
constexpr int QUESTIONS = 5;   // par joueur et par partie
constexpr int PROPOSEES = 10;  // demandées à l'IA à chaque préparation
constexpr size_t QUESTION_MAX = 192, REPONSE_MAX = 64;  // octets UTF-8, '\0' compris

struct Question {
  char texte[QUESTION_MAX] = "";
  char reponse[REPONSE_MAX] = "";
};

// Questions proposées par l'IA, lues dans son JSON ({"questions": [{"question": …, "reponse": …}]}) ;
// celles qui sont vides ou trop longues sont écartées. Retourne le nombre lu (au plus max).
int lireProposees(const char* json, Question* sortie, int max);
// Liste numérotée envoyée au vérificateur : "1. question -> réponse" une par ligne
void texteVerification(const Question* proposees, int nb, char* sortie, size_t taille);
// Verdict du juge ({"verdict": "JUSTE" ou "FAUX", "phrase": …}) ; false si illisible
bool lireVerdict(const char* json, bool& juste, char* phrase, size_t taille);

struct Joueur {
  uint8_t numero = 0;  // joueur de la table (1 à 4)
  Theme theme = MATHS;
  Niveau niveau = NEUF_ANS;
  Question questions[QUESTIONS];
  int nbQuestions = 0;  // préparées et acceptées
  Question anciennes[QUESTIONS];  // partie précédente : à ne pas reposer
  int nbAnciennes = 0;
  int score = 0;
};

class Partie {
 public:
  enum class Phase : uint8_t { Choix, Jeu, Fin };

  // Nouvelle partie avec ces joueurs (numéros de la table, dans l'ordre du jeu), choix au début
  void commencer(const uint8_t* numeros, int nb);
  Phase phase() const { return phase_; }
  int nbJoueurs() const { return nb_; }
  const Joueur& joueur(int i) const { return joueurs_[i]; }
  int indice(uint8_t numero) const;  // -1 si ce numéro ne joue pas

  // --- Choix : le joueur choisit() règle sa thématique, puis son niveau ---
  int choisit() const { return phase_ == Phase::Choix ? choisit_ : -1; }
  bool choixNiveau() const { return choixNiveau_; }  // false : la thématique
  bool changer(uint8_t numero, int sens);  // flèche gauche (-1) ou droite (+1) ; false si ignorée
  bool valider(uint8_t numero);            // false si ignoré ; après le dernier joueur : Phase::Jeu

  // --- Préparation des questions (pendant les choix des autres et pendant le jeu) ---
  int aPreparer() const;  // joueur qui a déjà choisi et à qui il manque des questions, -1 sinon
  void consignePreparation(int j, char* sortie, size_t taille) const;
  void consigneVerification(int j, char* sortie, size_t taille) const;
  // Garde les propositions acceptées (champs "ok" du JSON du vérificateur, dans l'ordre) jusqu'à
  // QUESTIONS ; une proposition sans verdict est écartée. Retourne le nombre ajouté.
  int garder(int j, const Question* proposees, int nb, const char* jsonVerification);

  // --- Jeu ---
  int auTour() const;  // joueur qui répond, -1 si la partie est finie
  int numeroQuestion() const { return tour_ / (nb_ ? nb_ : 1); }  // 0 à QUESTIONS - 1
  bool prete() const;  // la question du tour est préparée
  const Question& question() const;
  // Ce que dit la voix : "Joueur bleu, à toi ! " (seulement à plusieurs) puis la question
  void texteQuestion(const char* couleur, char* sortie, size_t taille) const;
  void consigneJugement(char* sortie, size_t taille) const;
  void repondre(bool juste);  // un point si juste, puis tour suivant
  // Rien entendu : true = reposer la question (une fois par tour) ; sinon la réponse compte comme
  // fausse (tour suivant) et texteRate() dit la bonne réponse
  bool rienEntendu();
  void texteRate(const Question& q, char* sortie, size_t taille) const;

  // --- Fin ---
  int rang(int j) const;  // 1 = premier ; égalité = même rang
  void rejouer();         // mêmes joueurs et mêmes choix, scores à 0, nouvelles questions

 private:
  void suivant();

  Joueur joueurs_[MAX_JOUEURS];
  int nb_ = 0;
  Phase phase_ = Phase::Choix;
  int choisit_ = 0;
  bool choixNiveau_ = false;
  int tour_ = 0;  // 0 à nb_ * QUESTIONS
  bool redemande_ = false;
};

}  // namespace quiz
