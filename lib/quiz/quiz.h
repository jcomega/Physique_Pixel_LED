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
constexpr int MAX_NOMS = 16;  // prénoms de la liste
constexpr size_t NOM_MAX = 24;  // octets UTF-8, '\0' compris

// Prénoms des joueurs, lus dans un fichier texte de la carte SD (un par ligne ; lignes vides et lignes
// commençant par # ignorées ; accents gardés, c'est la voix qui les dit). La liste n'est jamais dans le dépôt.
struct Noms {
  char noms[MAX_NOMS][NOM_MAX] = {};
  int nb = 0;
};
// Remplit la liste depuis le texte (au plus MAX_NOMS ; un prénom trop long est ignoré)
void lireNoms(const char* texte, Noms& noms);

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

// Mémoire des questions déjà posées pour un thème et un âge (HISTORIQUE_MAX au plus, les plus anciennes
// disparaissent) : gardée par le jeu dans un fichier de la carte SD, une question par ligne. Sert à ne pas
// redonner à l'IA des questions déjà vues et à écarter celles qu'elle propose quand même.
constexpr int HISTORIQUE_MAX = 60;
class Historique {
 public:
  void lire(const char* texte);                    // une question par ligne (lignes vides ignorées)
  // Texte à enregistrer (une question par ligne, '\0' final) ; si le tampon est trop petit, les plus
  // anciennes sont abandonnées. Retourne le nombre d'octets écrits (sans le '\0').
  size_t ecrire(char* sortie, size_t taille) const;
  // Même question, à la casse, aux accents, aux espaces et à la ponctuation près
  bool contient(const char* question) const;
  void ajouter(const char* question);              // en dernier ; rien si elle y est déjà
  int nombre() const { return nb_; }
  const char* question(int i) const { return q_[i]; }  // 0 = la plus ancienne

 private:
  char q_[HISTORIQUE_MAX][QUESTION_MAX] = {};
  int nb_ = 0;
};
// Retire des questions proposées celles que l'historique contient (l'ordre est gardé) ; retourne le reste
int ecarterDejaPosees(Question* questions, int nb, const Historique& historique);

struct Joueur {
  uint8_t numero = 0;  // joueur de la table (1 à 4)
  int nom = -1;        // prénom : rang dans la liste, -1 = invité (on dit « Joueur bleu »)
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

  // Liste de prénoms (à garder valable pendant la partie), avant commencer() ; nullptr ou vide : pas de
  // choix de prénom, tout le monde est « Joueur <couleur> »
  void definirNoms(const Noms* noms) { noms_ = noms; }
  // Nouvelle partie avec ces joueurs (numéros de la table, dans l'ordre du jeu), choix au début
  void commencer(const uint8_t* numeros, int nb);
  Phase phase() const { return phase_; }
  int nbJoueurs() const { return nb_; }
  const Joueur& joueur(int i) const { return joueurs_[i]; }
  int indice(uint8_t numero) const;  // -1 si ce numéro ne joue pas

  // --- Choix : le joueur choisit() règle son prénom (s'il y a une liste), sa thématique, puis son niveau.
  // Le prénom se choisit parmi ceux que personne n'a pris, ou « invité » (plusieurs invités possibles). ---
  int choisit() const { return phase_ == Phase::Choix ? choisit_ : -1; }
  bool choixNom() const { return phase_ == Phase::Choix && etape_ == Etape::Nom; }
  bool choixNiveau() const { return phase_ == Phase::Choix && etape_ == Etape::Niveau; }
  const char* nomJoueur(int j) const;  // prénom du joueur j, nullptr = invité
  bool changer(uint8_t numero, int sens);  // flèche gauche (-1) ou droite (+1) ; false si ignorée
  bool valider(uint8_t numero);            // false si ignoré ; après le dernier joueur : Phase::Jeu

  // --- Préparation des questions (pendant les choix des autres et pendant le jeu) ---
  int aPreparer() const;  // joueur qui a déjà choisi et à qui il manque des questions, -1 sinon
  // historique : questions déjà posées pour le thème et l'âge de ce joueur (peut être nullptr)
  void consignePreparation(int j, char* sortie, size_t taille, const Historique* historique = nullptr) const;
  void consigneVerification(int j, char* sortie, size_t taille) const;
  // Garde les propositions acceptées (champs "ok" du JSON du vérificateur, dans l'ordre) jusqu'à
  // QUESTIONS ; une proposition sans verdict est écartée. Retourne le nombre ajouté.
  int garder(int j, const Question* proposees, int nb, const char* jsonVerification);

  // --- Jeu ---
  int auTour() const;  // joueur qui répond, -1 si la partie est finie
  int numeroQuestion() const { return tour_ / (nb_ ? nb_ : 1); }  // 0 à QUESTIONS - 1
  bool prete() const;  // la question du tour est préparée
  const Question& question() const;
  // Ce que dit la voix : "<appel>, à toi ! " (seulement à plusieurs) puis la question ; appel = le prénom
  // du joueur ou « Joueur bleu »
  void texteQuestion(const char* appel, char* sortie, size_t taille) const;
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
  enum class Etape : uint8_t { Nom, Theme, Niveau };
  void suivant();
  void debutChoix();                  // étape de départ du joueur qui choisit
  bool nomPris(int nom, int pour) const;

  Joueur joueurs_[MAX_JOUEURS];
  int nb_ = 0;
  Phase phase_ = Phase::Choix;
  int choisit_ = 0;
  Etape etape_ = Etape::Theme;
  const Noms* noms_ = nullptr;
  int tour_ = 0;  // 0 à nb_ * QUESTIONS
  bool redemande_ = false;
};

}  // namespace quiz
