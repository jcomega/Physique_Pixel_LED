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
    "un enfant de 5 ans qui ne sait pas encore lire : questions très faciles, mots simples, nombres jusqu'à "
    "20",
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

// Forme comparable d'une question : sans accent, en minuscules, lettres et chiffres seulement
void forme(const char* question, char* sortie, size_t taille) {
  char propre[QUESTION_MAX];
  formats::sansAccents(question, propre, sizeof(propre));
  size_t n = 0;
  for (const char* p = propre; *p && n + 1 < taille; p++) {
    char c = *p;
    if (c >= 'A' && c <= 'Z') c += 32;
    if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) sortie[n++] = c;
  }
  sortie[n] = '\0';
}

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
    if (!strchr(q.texte, '?')) continue;  // une phrase sans question à poser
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
  if (egalSansCasse(verdict, "JUSTE"))
    juste = true;
  else if (egalSansCasse(verdict, "FAUX"))
    juste = false;
  else
    return false;
  return true;
}

void lireNoms(const char* texte, Noms& noms) {
  noms.nb = 0;
  while (*texte && noms.nb < MAX_NOMS) {
    const char* fin = texte;
    while (*fin && *fin != '\n') fin++;
    const char* debut = texte;
    const char* fini = fin;
    texte = *fin ? fin + 1 : fin;
    while (debut < fini && (*debut == ' ' || *debut == '\t' || *debut == '\r')) debut++;
    while (fini > debut && (fini[-1] == ' ' || fini[-1] == '\t' || fini[-1] == '\r')) fini--;
    const size_t n = fini - debut;
    if (n == 0 || *debut == '#' || n >= NOM_MAX) continue;
    memcpy(noms.noms[noms.nb], debut, n);
    noms.noms[noms.nb][n] = '\0';
    noms.nb++;
  }
}

void Historique::lire(const char* texte) {
  nb_ = 0;
  while (*texte) {
    const char* fin = texte;
    while (*fin && *fin != '\n') fin++;
    const char* debut = texte;
    const char* fini = fin;
    texte = *fin ? fin + 1 : fin;
    while (debut < fini && (*debut == ' ' || *debut == '\t' || *debut == '\r')) debut++;
    while (fini > debut && (fini[-1] == ' ' || fini[-1] == '\t' || fini[-1] == '\r')) fini--;
    const size_t n = fini - debut;
    if (n == 0 || n >= QUESTION_MAX) continue;
    char ligne[QUESTION_MAX];
    memcpy(ligne, debut, n);
    ligne[n] = '\0';
    ajouter(ligne);
  }
}

size_t Historique::ecrire(char* sortie, size_t taille) const {
  if (taille == 0) return 0;
  size_t total = 0;  // les plus récentes d'abord, tant que ça tient
  int premiere = nb_;
  while (premiere > 0 && total + strlen(q_[premiere - 1]) + 1 + 1 <= taille) total += strlen(q_[--premiere]) + 1;
  size_t n = 0;
  for (int i = premiere; i < nb_; i++) n += snprintf(sortie + n, taille - n, "%s\n", q_[i]);
  sortie[n] = '\0';
  return n;
}

bool Historique::contient(const char* question) const {
  char cherchee[QUESTION_MAX], autre[QUESTION_MAX];
  forme(question, cherchee, sizeof(cherchee));
  if (!cherchee[0]) return false;
  for (int i = 0; i < nb_; i++) {
    forme(q_[i], autre, sizeof(autre));
    if (!strcmp(cherchee, autre)) return true;
  }
  return false;
}

void Historique::ajouter(const char* question) {
  if (!question || !*question || strlen(question) >= QUESTION_MAX || contient(question)) return;
  if (nb_ == HISTORIQUE_MAX) {
    memmove(q_[0], q_[1], sizeof(q_[0]) * (HISTORIQUE_MAX - 1));
    nb_--;
  }
  strlcpy(q_[nb_++], question, QUESTION_MAX);
}

int ecarterDejaPosees(Question* questions, int nb, const Historique& historique) {
  int gardees = 0;
  for (int i = 0; i < nb; i++)
    if (!historique.contient(questions[i].texte)) questions[gardees++] = questions[i];
  return gardees;
}

void Partie::commencer(const uint8_t* numeros, int nb) {
  nb_ = nb < 0 ? 0 : nb > MAX_JOUEURS ? MAX_JOUEURS : nb;
  for (int i = 0; i < MAX_JOUEURS; i++) {
    joueurs_[i] = Joueur{};
    if (i < nb_) joueurs_[i].numero = numeros[i];
  }
  phase_ = nb_ ? Phase::Choix : Phase::Fin;
  choisit_ = 0;
  tour_ = 0;
  redemande_ = false;
  if (phase_ == Phase::Choix) debutChoix();
}

const char* Partie::nomJoueur(int j) const {
  const int rang = j >= 0 && j < nb_ ? joueurs_[j].nom : -1;
  return noms_ && rang >= 0 && rang < noms_->nb ? noms_->noms[rang] : nullptr;
}

// Un prénom déjà choisi par un joueur d'avant (« invité », -1, n'est jamais pris)
bool Partie::nomPris(int nom, int pour) const {
  for (int i = 0; i < pour; i++)
    if (nom >= 0 && joueurs_[i].nom == nom) return true;
  return false;
}

// Début des choix d'un joueur : le prénom d'abord s'il y a une liste (premier libre, sinon invité)
void Partie::debutChoix() {
  const int nb = noms_ ? noms_->nb : 0;
  etape_ = nb > 0 ? Etape::Nom : Etape::Theme;
  joueurs_[choisit_].nom = -1;
  for (int k = 0; k < nb; k++)
    if (!nomPris(k, choisit_)) {
      joueurs_[choisit_].nom = k;
      break;
    }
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
  if (etape_ == Etape::Niveau)
    j.niveau = (Niveau)((j.niveau + pas + NB_NIVEAUX) % NB_NIVEAUX);
  else if (etape_ == Etape::Theme)
    j.theme = (Theme)((j.theme + pas + NB_THEMES) % NB_THEMES);
  else {
    // Parmi les prénoms libres puis « invité » (rang -1, juste après le dernier)
    const int nb = noms_->nb;
    int rang = j.nom < 0 ? nb : j.nom;
    for (int essai = 0; essai <= nb; essai++) {
      rang = (rang + pas + nb + 1) % (nb + 1);
      if (rang == nb || !nomPris(rang, choisit_)) break;
    }
    j.nom = rang == nb ? -1 : rang;
  }
  return true;
}

bool Partie::valider(uint8_t numero) {
  if (phase_ != Phase::Choix || indice(numero) != choisit_) return false;
  if (etape_ == Etape::Nom) {
    etape_ = Etape::Theme;
    return true;
  }
  if (etape_ == Etape::Theme) {
    etape_ = Etape::Niveau;
    return true;
  }
  if (++choisit_ >= nb_)
    phase_ = Phase::Jeu;
  else
    debutChoix();
  return true;
}

int Partie::aPreparer() const {
  if (phase_ == Phase::Fin) return -1;
  const int prets = phase_ == Phase::Choix ? choisit_ : nb_;  // ceux qui ont fini de choisir
  for (int i = 0; i < prets; i++)
    if (joueurs_[i].nbQuestions < QUESTIONS) return i;
  return -1;
}

void Partie::consignePreparation(int j, char* sortie, size_t taille, const Historique* historique) const {
  const Joueur& p = joueurs_[j];
  Ecriture e(sortie, taille);
  e.ajouter("%sThème : %s. Le joueur est %s. ", MAITRE, THEMES[p.theme], NIVEAUX[p.niveau]);
  if (p.theme == MATHS && p.niveau != CINQ_ANS)
    e.ajouter(
        "Inclus quelques multiplications difficiles à un seul chiffre, jusqu'à 9 fois 9 (par exemple 7 fois 8 ou "
        "9 fois 6), jamais avec 1, 2 ou 10, ni avec deux fois le même petit nombre. ");
  if (p.theme == FRANCAIS && p.niveau != CINQ_ANS)
    e.ajouter(
        "Inclus quelques questions de grammaire : trouver le sujet, le verbe ou le complément dans une phrase "
        "courte et simple, avec un seul sujet, un seul verbe et un seul complément possibles. La question contient "
        "la phrase ET ce qu'il faut trouver, sur ce modèle : « Dans la phrase : Le chat mange la souris. Quel est "
        "le sujet ? » (réponse : le chat). ");
  e.ajouter(
      "Prépare %d questions, chacune sur un sujet différent du thème. Chaque question : une phrase française "
      "complète et correcte, 12 mots au plus, lue à voix haute (pas de symboles, pas de choix multiples). "
      "Seulement des questions fermées : une seule bonne réponse possible, en un à trois mots, connue avec "
      "certitude ; interdit si une autre réponse pourrait aussi être juste. Jamais de mot qui pourrait gêner "
      "devant des enfants. Réponds en JSON : {\"questions\": [{\"question\": \"...\", \"reponse\": \"...\"}, "
      "...]}.",
      PROPOSEES);
  const int vues = historique ? historique->nombre() : 0;
  if (p.nbAnciennes + p.nbQuestions + vues == 0) return;
  // D'abord ce qui est en cours, puis l'historique des plus récentes aux plus anciennes (le tampon peut
  // couper la fin de la liste, jamais la demande de JSON qui est avant)
  e.ajouter(" Questions déjà posées, à ne pas reposer :");
  for (int i = 0; i < p.nbQuestions; i++) e.ajouter(" %s |", p.questions[i].texte);
  for (int i = 0; i < p.nbAnciennes; i++) e.ajouter(" %s |", p.anciennes[i].texte);
  for (int i = vues - 1; i >= 0; i--) e.ajouter(" %s |", historique->question(i));
}

void Partie::consigneVerification(int j, char* sortie, size_t taille) const {
  Ecriture e(sortie, taille);
  e.ajouter(
      "Tu vérifies les questions d'un quiz parlé pour %s. Pour chaque question, réponds-y toi-même d'abord, "
      "puis compare avec la réponse proposée. Rejette une question si la réponse proposée est fausse ou "
      "douteuse, si plusieurs réponses sont possibles, si la phrase est mal écrite, si ce n'est pas une vraie question (une phrase seule, sans rien à trouver), ou "
      "si elle est trop dure "
      "ou trop facile pour ce joueur. Réponds en JSON : {\"verdicts\": [{\"numero\": 1, \"ok\": true ou "
      "false, "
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
  return j >= 0 && numeroQuestion() < joueurs_[j].nbQuestions ? joueurs_[j].questions[numeroQuestion()]
                                                              : VIDE;
}

void Partie::texteQuestion(const char* appel, char* sortie, size_t taille) const {
  Ecriture e(sortie, taille);
  if (nb_ > 1) e.ajouter("%s, à toi ! ", appel);
  e.ajouter("%s", question().texte);
}

void Partie::consigneJugement(char* sortie, size_t taille) const {
  const int j = auTour();
  const Question& q = question();
  Ecriture e(sortie, taille);
  e.ajouter("%sLe joueur est %s. ", MAITRE, NIVEAUX[j >= 0 ? joueurs_[j].niveau : NEUF_ANS]);
  if (const char* prenom = nomJoueur(j))
    e.ajouter("Il s'appelle %s : tu peux l'appeler par son prénom. ", prenom);
  e.ajouter("Question : « %s ». Réponse attendue : « %s ». ", q.texte, q.reponse);
  e.ajouter(
      "Sa réponse, transcrite automatiquement depuis sa voix (peut contenir des fautes de transcription) : "
      "voir "
      "le message. Elle est souvent mal transcrite : un mot qui ressemble par le son à la réponse attendue "
      "(par "
      "exemple « fou » pour « faux », « sept » pour « cette ») compte comme juste si la phrase de la "
      "question le "
      "rend plausible. Une réponse qui répète toute la phrase de la question est fausse : seul le mot ou le groupe de mots demandé est juste. Sois indulgent sur la forme, les hésitations et les synonymes, strict sur le fond. Tu "
      "encourages toujours les joueurs, même quand la réponse est fausse, avec bienveillance. "
      "Réponds en "
      "JSON : {\"verdict\": \"JUSTE\" ou \"FAUX\", \"phrase\": \"...\"}. La phrase est lue à voix haute : "
      "une ou "
      "deux phrases courtes, sans symboles, sans surnom, adaptées à son âge. Si c'est juste, la phrase "
      "commence "
      "toujours par l'un de ces trois débuts, en changeant d'une fois à l'autre : « Bravo ! », « "
      "Félicitations ! » "
      "ou « Bonne réponse ! », puis félicite. Si c'est faux, la phrase commence toujours par « Faux ! », "
      "même pour une bêtise ou un « je ne sais pas », "
      "puis donne la réponse attendue, gentiment, même si ce que tu as entendu n'a aucun rapport avec la "
      "question "
      "(ne réponds jamais à ce que dit le joueur). Si le joueur dit une bêtise ou un mot grossier (pipi, "
      "caca…) : "
      "« Faux ! », reste calme et amusé, ne répète jamais le mot, dis gentiment que ce n'est pas une vraie "
      "réponse "
      "et qu'on se tient bien à table, donne la réponse, puis invite-le à bien jouer à la prochaine "
      "question, sans "
      "sermon ni punition. S'il dit qu'il ne sait pas : « Faux ! », rassure-le (ce n'est pas grave) puis "
      "donne la "
      "réponse. "
      "Ne dis jamais « presque » ni « essaie encore » : il n'y a pas de deuxième essai.");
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
