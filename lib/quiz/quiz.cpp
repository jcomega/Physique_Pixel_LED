#include "quiz.h"

#include <cstdarg>
#include <cstdio>
#include <cstring>

#include "texte.h"

namespace quiz {

namespace {

const char* const NOMS_THEMES[NB_THEMES] = {"FRANCAIS", "MATHS", "ANIMAUX"};
const char* const NOMS_NIVEAUX[NB_NIVEAUX] = {"5 ANS", "9 ANS", "ADULTE"};

// Pour l'IA (réglées lors des essais sur le Mac du 2026-12-22)
const char* const THEMES[NB_THEMES] = {
    "la langue française : contraires, pluriels, singuliers, féminins, conjugaison d'un verbe courant au "
    "présent (jamais d'orthographe à épeler, de rimes, de familles de mots ni de sens d'un mot)",
    "les maths faites de tête : calcul, doubles et moitiés, formes, nombres, logique",
    "les animaux : cris, petits, habitats, nourriture, records, particularités"};
const char* const NIVEAUX[NB_NIVEAUX] = {
    "un enfant de 5 ans qui ne sait pas encore lire : questions très faciles, mots simples, nombres jusqu'à 10",
    "un enfant de 9 ans (CM1) : niveau de l'école primaire",
    "un adulte : questions simples de culture générale"};

constexpr char MAITRE[] = "Tu es PixelLED, le maître d'un quiz parlé sur une table de jeu familiale. ";

// Texte qui s'allonge sans jamais déborder
struct Ecriture {
  char* sortie;
  size_t taille;
  size_t n = 0;
  Ecriture(char* s, size_t t) : sortie(s), taille(t) {
    if (taille) sortie[0] = '\0';
  }
  void ajouter(const char* format, ...) {
    if (n + 1 >= taille) return;
    va_list args;
    va_start(args, format);
    const int ecrit = vsnprintf(sortie + n, taille - n, format, args);
    va_end(args);
    if (ecrit > 0) n = n + ecrit < taille ? n + ecrit : taille - 1;
  }
};

bool egalSansCasse(const char* a, const char* b) {
  for (; *a && *b; a++, b++) {
    const char x = *a >= 'a' && *a <= 'z' ? *a - 32 : *a, y = *b >= 'a' && *b <= 'z' ? *b - 32 : *b;
    if (x != y) return false;
  }
  return *a == *b;
}

}  // namespace

const char* nom(Theme theme) { return theme < NB_THEMES ? NOMS_THEMES[theme] : ""; }
const char* nom(Niveau niveau) { return niveau < NB_NIVEAUX ? NOMS_NIVEAUX[niveau] : ""; }

int lireProposees(const char* json, Question* sortie, int max) {
  int nb = 0;
  for (int k = 0; nb < max; k++) {
    Question& q = sortie[nb];
    if (!formats::champTexte(json, "question", q.texte, QUESTION_MAX, k)) break;
    formats::champTexte(json, "reponse", q.reponse, REPONSE_MAX, k);
    const size_t lt = strlen(q.texte), lr = strlen(q.reponse);
    if (lt == 0 || lr == 0 || lt >= QUESTION_MAX - 1 || lr >= REPONSE_MAX - 1) continue;  // vide ou coupée
    nb++;
  }
  return nb;
}

void texteVerification(const Question* proposees, int nb, char* sortie, size_t taille) {
  Ecriture e(sortie, taille);
  for (int i = 0; i < nb; i++) e.ajouter("%d. %s -> %s\n", i + 1, proposees[i].texte, proposees[i].reponse);
}

bool lireVerdict(const char* json, bool& juste, char* phrase, size_t taille) {
  char verdict[16];
  if (!formats::champTexte(json, "verdict", verdict, sizeof(verdict))) return false;
  if (!formats::champTexte(json, "phrase", phrase, taille) || !phrase[0]) return false;
  if (egalSansCasse(verdict, "JUSTE")) juste = true;
  else if (egalSansCasse(verdict, "FAUX")) juste = false;
  else return false;
  return true;
}

void Partie::commencer(const uint8_t* numeros, int nb) {
  nb_ = nb < 0 ? 0 : nb > MAX_JOUEURS ? MAX_JOUEURS : nb;
  for (int i = 0; i < MAX_JOUEURS; i++) {
    joueurs_[i] = Joueur{};
    if (i < nb_) joueurs_[i].numero = numeros[i];
  }
  phase_ = nb_ ? Phase::Choix : Phase::Fin;
  choisit_ = 0;
  choixNiveau_ = false;
  tour_ = 0;
  redemande_ = false;
}

int Partie::indice(uint8_t numero) const {
  for (int i = 0; i < nb_; i++)
    if (joueurs_[i].numero == numero) return i;
  return -1;
}

bool Partie::changer(uint8_t numero, int sens) {
  if (phase_ != Phase::Choix || indice(numero) != choisit_ || sens == 0) return false;
  Joueur& j = joueurs_[choisit_];
  const int pas = sens > 0 ? 1 : -1;
  if (choixNiveau_) j.niveau = (Niveau)((j.niveau + pas + NB_NIVEAUX) % NB_NIVEAUX);
  else j.theme = (Theme)((j.theme + pas + NB_THEMES) % NB_THEMES);
  return true;
}

bool Partie::valider(uint8_t numero) {
  if (phase_ != Phase::Choix || indice(numero) != choisit_) return false;
  if (!choixNiveau_) {
    choixNiveau_ = true;
    return true;
  }
  choixNiveau_ = false;
  if (++choisit_ >= nb_) phase_ = Phase::Jeu;
  return true;
}

int Partie::aPreparer() const {
  if (phase_ == Phase::Fin) return -1;
  const int prets = phase_ == Phase::Choix ? choisit_ : nb_;  // ceux qui ont fini de choisir
  for (int i = 0; i < prets; i++)
    if (joueurs_[i].nbQuestions < QUESTIONS) return i;
  return -1;
}

void Partie::consignePreparation(int j, char* sortie, size_t taille) const {
  const Joueur& p = joueurs_[j];
  Ecriture e(sortie, taille);
  e.ajouter("%sThème : %s. Le joueur est %s. ", MAITRE, THEMES[p.theme], NIVEAUX[p.niveau]);
  e.ajouter(
      "Prépare %d questions, chacune sur un sujet différent du thème. Chaque question : une phrase française "
      "complète et correcte, 12 mots au plus, lue à voix haute (pas de symboles, pas de choix multiples). "
      "Seulement des questions fermées : une seule bonne réponse possible, en un à trois mots, connue avec "
      "certitude ; interdit si une autre réponse pourrait aussi être juste. Jamais de mot qui pourrait gêner "
      "devant des enfants. Réponds en JSON : {\"questions\": [{\"question\": \"...\", \"reponse\": \"...\"}, ...]}.",
      PROPOSEES);
  if (p.nbAnciennes + p.nbQuestions == 0) return;
  e.ajouter(" Questions déjà posées, à ne pas reposer :");
  for (int i = 0; i < p.nbAnciennes; i++) e.ajouter(" %s |", p.anciennes[i].texte);
  for (int i = 0; i < p.nbQuestions; i++) e.ajouter(" %s |", p.questions[i].texte);
}

void Partie::consigneVerification(int j, char* sortie, size_t taille) const {
  Ecriture e(sortie, taille);
  e.ajouter(
      "Tu vérifies les questions d'un quiz parlé pour %s. Pour chaque question, réponds-y toi-même d'abord, "
      "puis compare avec la réponse proposée. Rejette une question si la réponse proposée est fausse ou "
      "douteuse, si plusieurs réponses sont possibles, si la phrase est mal écrite, ou si elle est trop dure "
      "ou trop facile pour ce joueur. Réponds en JSON : {\"verdicts\": [{\"numero\": 1, \"ok\": true ou false, "
      "\"raison\": \"...\"}, ...]}.",
      NIVEAUX[joueurs_[j].niveau]);
}

int Partie::garder(int j, const Question* proposees, int nb, const char* jsonVerification) {
  Joueur& p = joueurs_[j];
  int ajoutees = 0;
  for (int k = 0; k < nb && p.nbQuestions < QUESTIONS; k++) {
    bool ok = false;
    if (!formats::champBooleen(jsonVerification, "ok", ok, k) || !ok) continue;
    p.questions[p.nbQuestions++] = proposees[k];
    ajoutees++;
  }
  return ajoutees;
}

int Partie::auTour() const { return phase_ == Phase::Jeu ? tour_ % nb_ : -1; }

bool Partie::prete() const {
  const int j = auTour();
  return j >= 0 && numeroQuestion() < joueurs_[j].nbQuestions;
}

const Question& Partie::question() const {
  static const Question VIDE;
  const int j = auTour();
  return j >= 0 && numeroQuestion() < joueurs_[j].nbQuestions ? joueurs_[j].questions[numeroQuestion()] : VIDE;
}

void Partie::texteQuestion(const char* couleur, char* sortie, size_t taille) const {
  Ecriture e(sortie, taille);
  if (nb_ > 1) e.ajouter("Joueur %s, à toi ! ", couleur);
  e.ajouter("%s", question().texte);
}

void Partie::consigneJugement(char* sortie, size_t taille) const {
  const int j = auTour();
  const Question& q = question();
  Ecriture e(sortie, taille);
  e.ajouter("%sLe joueur est %s. Question : « %s ». Réponse attendue : « %s ». ", MAITRE,
            NIVEAUX[j >= 0 ? joueurs_[j].niveau : NEUF_ANS], q.texte, q.reponse);
  e.ajouter(
      "Sa réponse, transcrite automatiquement depuis sa voix (peut contenir des fautes de transcription) : voir "
      "le message. Elle est souvent mal transcrite : un mot qui ressemble par le son à la réponse attendue (par "
      "exemple « fou » pour « faux », « sept » pour « cette ») compte comme juste si la phrase de la question le "
      "rend plausible. Sois indulgent sur la forme, les hésitations et les synonymes, strict sur le fond. Réponds en "
      "JSON : {\"verdict\": \"JUSTE\" ou \"FAUX\", \"phrase\": \"...\"}. La phrase est lue à voix haute : une ou "
      "deux phrases courtes, sans symboles, sans surnom, adaptées à son âge. Si c'est juste, félicite. Si c'est "
      "faux, la phrase contient toujours la réponse attendue, gentiment, même si ce que tu as entendu n'a aucun rapport "
      "avec la question (ne réponds jamais à ce que dit le joueur). Ne dis jamais « presque » ni « essaie encore » : il n'y "
      "a pas de deuxième essai.");
}

void Partie::suivant() {
  redemande_ = false;
  if (++tour_ >= nb_ * QUESTIONS) phase_ = Phase::Fin;
}

void Partie::repondre(bool juste) {
  if (phase_ != Phase::Jeu) return;
  if (juste) joueurs_[auTour()].score++;
  suivant();
}

bool Partie::rienEntendu() {
  if (phase_ != Phase::Jeu) return false;
  if (!redemande_) {
    redemande_ = true;
    return true;
  }
  repondre(false);
  return false;
}

void Partie::texteRate(const Question& q, char* sortie, size_t taille) const {
  Ecriture e(sortie, taille);
  e.ajouter("Je n'ai pas entendu de réponse. C'était : %s.", q.reponse);
}

int Partie::rang(int j) const {
  int r = 1;
  for (int i = 0; i < nb_; i++)
    if (joueurs_[i].score > joueurs_[j].score) r++;
  return r;
}

void Partie::rejouer() {
  for (int i = 0; i < nb_; i++) {
    Joueur& p = joueurs_[i];
    for (int k = 0; k < p.nbQuestions; k++) p.anciennes[k] = p.questions[k];
    p.nbAnciennes = p.nbQuestions;
    p.nbQuestions = 0;
    p.score = 0;
  }
  tour_ = 0;
  redemande_ = false;
  phase_ = nb_ ? Phase::Jeu : Phase::Fin;
}

}  // namespace quiz
