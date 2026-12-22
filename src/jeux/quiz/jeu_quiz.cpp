#include "jeu_quiz.h"

#include "journal.h"
#include "sons.h"
#include "texte.h"

#ifndef MISTRAL_CLE
#define MISTRAL_CLE ""  // secrets.ini sans clé : l'écran dit qu'elle manque
#endif

using quiz::Partie;

namespace {

constexpr size_t NOM_VOIX = 40;  // « Joueur bleu » ou prénom

constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}
constexpr uint16_t BLANC = 0xFFFF, GRIS = rgb(0x88, 0x88, 0x88), ROUGE = rgb(0xff, 0x33, 0x33),
                   ORANGE = rgb(0xff, 0x99, 0x00), VERT = rgb(0x40, 0xff, 0x40), JAUNE = rgb(0xff, 0xd0, 0x00);

// Joueurs 1 à 4 : couleurs de data/index.html, nom à l'écran et nom dit par la voix
const uint16_t COULEURS[noyau::Reseau::MAX_JOUEURS + 1] = {BLANC, rgb(255, 64, 64), rgb(64, 160, 255),
                                                          rgb(64, 255, 64), rgb(255, 208, 0)};
const char* const NOMS[noyau::Reseau::MAX_JOUEURS + 1] = {"TABLE", "ROUGE", "BLEU", "VERT", "JAUNE"};
const char* const NOMS_DITS[noyau::Reseau::MAX_JOUEURS + 1] = {"", "rouge", "bleu", "vert", "jaune"};

uint8_t borne(uint8_t numero) { return numero <= noyau::Reseau::MAX_JOUEURS ? numero : 0; }

// Texte UTF-8 dans le journal, sans accent (le journal est lu sur le Mac comme le port série)
void journaliser(const char* debut, const char* texte) {
  char propre[400];
  formats::sansAccents(texte, propre, sizeof(propre));
  noyau::journal.printf("Quiz : %s%s\n", debut, propre);
}

// Texte pour l'écran : sans accent, en majuscules, coupé à max lettres
void enMajuscules(const char* utf8, char* sortie, size_t taille, size_t max) {
  char propre[64];
  formats::sansAccents(utf8, propre, sizeof(propre));
  size_t n = 0;
  for (; propre[n] && n < max && n + 1 < taille; n++)
    sortie[n] = propre[n] >= 'a' && propre[n] <= 'z' ? propre[n] - 32 : propre[n];
  sortie[n] = '\0';
}

}  // namespace

void JeuQuiz::appel(int j, char* sortie, size_t taille) const {
  const char* prenom = partie_.nomJoueur(j);
  if (prenom) strlcpy(sortie, prenom, taille);
  else snprintf(sortie, taille, "Joueur %s", NOMS_DITS[borne(partie_.joueur(j).numero)]);
}

void JeuQuiz::affiche(int j, char* sortie, size_t taille) const {
  const char* prenom = partie_.nomJoueur(j);
  if (prenom) enMajuscules(prenom, sortie, taille, 18);
  else strlcpy(sortie, NOMS[borne(partie_.joueur(j).numero)], taille);
}

void JeuQuiz::init(noyau::Contexte& contexte) {
  c_ = &contexte;
  image_ = c_->arene->allouer<uint16_t>((size_t)noyau::Ecran::LARGEUR * noyau::Ecran::HAUTEUR);
  voix_ = c_->arene->allouer<int16_t>(ECHANTILLONS);
  if (!image_ || !voix_) {
    noyau::journal.println("Quiz : memoire insuffisante");
    quitter();
    return;
  }
  toile_.attacher(image_);
  dessin_.preparer();
  noyau::sons::charger(*c_->stockage, *c_->arene, noyau::sons::FLECHE, sonFleche_);
  noyau::sons::charger(*c_->stockage, *c_->arene, noyau::sons::VICTOIRE, sonVictoire_);
  // Prénoms des joueurs (absent : tout le monde est « Joueur <couleur> »)
  char liste[1024];
  const size_t lus = c_->stockage->lire("joueurs.txt", reinterpret_cast<uint8_t*>(liste), sizeof(liste) - 1);
  liste[lus] = '\0';
  quiz::lireNoms(liste, noms_);
  partie_.definirNoms(&noms_);
  noyau::journal.printf("Quiz : %d prenom(s) dans joueurs.txt\n", noms_.nb);
  debut_ = derniere_ = millis();
  c_->reseau->texteTous("Quiz : Valider pour jouer");
}

void JeuQuiz::fin() {
  c_->audio->arreter();
  // L'enregistrement écrit dans l'arène, qui va être réutilisée : on attend qu'il s'arrête
  const uint32_t debut = millis();
  while (c_->audio->enEnregistrement() && millis() - debut < 500) delay(1);
  noyau::mistral::fermer();
}

void JeuQuiz::evenement(const noyau::Evenement& e) {
  using noyau::TypeEvenement;
  const bool valider = e.type == TypeEvenement::Valider || e.type == TypeEvenement::Bouton;
  if (etape_ == Etape::Choix) {
    const int sens = e.type == TypeEvenement::Gauche ? -1 : e.type == TypeEvenement::Droite ? 1 : 0;
    if (sens && partie_.changer(e.joueur, sens)) noyau::sons::jouer(*c_->audio, sonFleche_);
    if (e.type == TypeEvenement::Valider && partie_.valider(e.joueur)) {
      noyau::sons::jouer(*c_->audio, sonFleche_);
      if (partie_.phase() == Partie::Phase::Jeu) etape_ = Etape::Prepare;
    }
    return;
  }
  if (!valider) return;
  switch (etape_) {
    case Etape::Accueil: commencer(); break;
    case Etape::Ecoute:
      rien_ = false;  // coupé à la main : on juge ce qui est là
      c_->audio->arreter();
      break;
    case Etape::Fin:
      c_->audio->arreter();  // retour à l'accueil : nouvelle partie, nouveaux choix
      echecs_ = 0;
      etape_ = Etape::Accueil;
      break;
    case Etape::Erreur:
      echecs_ = 0;
      etape_ = reprise_;
      if (reprise_ == Etape::Pose) poser();
      else if (reprise_ == Etape::Juge) juger();
      break;
    default: break;
  }
}

// Les joueurs connectés jouent, dans l'ordre de leur numéro
void JeuQuiz::commencer() {
  if (!c_->audio->microsOk()) return echouer("MICROS ABSENTS", Etape::Accueil);
  if (!*MISTRAL_CLE) return echouer("PAS DE CLE", Etape::Accueil);
  uint8_t numeros[quiz::MAX_JOUEURS];
  int nb = 0;
  for (uint8_t j = 1; j <= noyau::Reseau::MAX_JOUEURS && nb < quiz::MAX_JOUEURS; j++)
    if (c_->reseau->connecte(j)) numeros[nb++] = j;
  if (nb == 0) return;
  partie_.commencer(numeros, nb);
  echecs_ = 0;
  etape_ = Etape::Choix;
  noyau::journal.printf("Quiz : %d joueur(s)\n", nb);
}

void JeuQuiz::echouer(const char* motif, Etape reprise) {
  strlcpy(erreur_, motif, sizeof(erreur_));
  noyau::journal.printf("Quiz : %s\n", erreur_);
  reprise_ = reprise;
  etape_ = Etape::Erreur;
}

void JeuQuiz::actualiser(uint32_t) {
  // Préparation des questions, en fond pendant les choix, puis avant la première question
  if (appel_ == Appel::Preparation || appel_ == Appel::Verification) finirPreparation();
  else if (appel_ == Appel::Aucun && (etape_ == Etape::Choix || etape_ == Etape::Prepare) && partie_.aPreparer() >= 0)
    preparer();
  switch (etape_) {
    case Etape::Prepare:
      if (appel_ == Appel::Aucun && partie_.aPreparer() < 0) poser();
      break;
    case Etape::Pose:
      if (!suivreVoix() || etape_ != Etape::Pose) break;
      if (!c_->audio->enregistrer(voix_, ECHANTILLONS)) {
        echouer("MICROS OCCUPES", Etape::Pose);
        break;
      }
      parole_ = calculs::DetecteurParole{};
      analyses_ = 0;
      rien_ = false;
      etape_ = Etape::Ecoute;
      break;
    case Etape::Ecoute: ecouter(); break;
    case Etape::Juge:
      if (suivreVoix() && etape_ == Etape::Juge) {
        debutPause_ = millis();
        etape_ = Etape::Pause;
      }
      break;
    case Etape::Pause:
      if (millis() - debutPause_ < PAUSE_MS) break;
      if (partie_.phase() != Partie::Phase::Fin) {
        poser();
        break;
      }
      etape_ = Etape::Fin;
      noyau::sons::jouer(*c_->audio, sonVictoire_);
      for (int j = 0; j < partie_.nbJoueurs(); j++)
        noyau::journal.printf("Quiz : %s %d/%d, rang %d\n", NOMS[borne(partie_.joueur(j).numero)],
                              partie_.joueur(j).score, quiz::QUESTIONS, partie_.rang(j));
      break;
    default: break;
  }
  suivreBouche();
}

// --- Mémoire des questions déjà posées : un fichier par thème et par âge sur la carte SD (sans carte : vide) ---
namespace {
void nomHistorique(const quiz::Joueur& j, char* sortie, size_t taille) {
  snprintf(sortie, taille, "historique_%d_%d.txt", (int)j.theme, (int)j.niveau);
}
}  // namespace

void JeuQuiz::chargerHistorique(int j) {
  char nom[32];
  nomHistorique(partie_.joueur(j), nom, sizeof(nom));
  size_t lus = c_->stockage->estMontee()
                   ? c_->stockage->lire(nom, reinterpret_cast<uint8_t*>(fichier_), sizeof(fichier_) - 1)
                   : 0;
  fichier_[lus] = '\0';
  hist_.lire(fichier_);
}

void JeuQuiz::enregistrerHistorique(int j) {
  if (!c_->stockage->estMontee()) return;
  char nom[32];
  nomHistorique(partie_.joueur(j), nom, sizeof(nom));
  const size_t n = hist_.ecrire(fichier_, sizeof(fichier_));
  if (!c_->stockage->ecrire(nom, reinterpret_cast<const uint8_t*>(fichier_), n))
    noyau::journal.printf("Quiz : historique %s non ecrit\n", nom);
}

// --- Préparation : l'IA propose des questions, un second appel les vérifie ---
void JeuQuiz::preparer() {
  prepare_ = partie_.aPreparer();
  chargerHistorique(prepare_);
  partie_.consignePreparation(prepare_, consigne_, sizeof(consigne_), &hist_);
  noyau::mistral::Demande d;
  d.consigne = consigne_;
  d.texte = "Prépare les questions.";
  d.json = true;
  d.dire = false;
  d.jetons = 1000;
  d.temperature = 0.9f;
  if (noyau::mistral::demander(MISTRAL_CLE, d)) appel_ = Appel::Preparation;
  else if (++echecs_ >= ECHECS_MAX) echouer("MEMOIRE ?", etape_);
}

void JeuQuiz::finirPreparation() {
  using noyau::mistral::Etat;
  const Etat m = noyau::mistral::etat();
  if (m == Etat::EnCours) return;
  const Appel appel = appel_;
  appel_ = Appel::Aucun;
  bool rate = m != Etat::Fait;
  if (!rate && appel == Appel::Preparation) {
    nbProposees_ = quiz::lireProposees(noyau::mistral::reponse(), proposees_, quiz::PROPOSEES);
    const int lues = nbProposees_;
    nbProposees_ = quiz::ecarterDejaPosees(proposees_, nbProposees_, hist_);
    if (nbProposees_ < lues) noyau::journal.printf("Quiz : %d question(s) deja posee(s) ecartee(s)\n", lues - nbProposees_);
    rate = nbProposees_ == 0;
    if (!rate) {
      quiz::texteVerification(proposees_, nbProposees_, texte_, sizeof(texte_));
      partie_.consigneVerification(prepare_, consigne_, sizeof(consigne_));
      noyau::mistral::Demande d;
      d.consigne = consigne_;
      d.texte = texte_;
      d.json = true;
      d.dire = false;
      d.jetons = 800;
      d.temperature = 0;
      rate = !noyau::mistral::demander(MISTRAL_CLE, d);
      if (!rate) appel_ = Appel::Verification;
    }
  } else if (!rate) {
    const quiz::Joueur& j = partie_.joueur(prepare_);
    const int avant = j.nbQuestions;
    const int gardees = partie_.garder(prepare_, proposees_, nbProposees_, noyau::mistral::reponse());
    noyau::journal.printf("Quiz : %s, %d questions sur %d acceptees\n", NOMS[borne(j.numero)], gardees, nbProposees_);
    for (int i = avant; i < j.nbQuestions; i++) {
      journaliser("  ", j.questions[i].texte);
      journaliser("    -> ", j.questions[i].reponse);
    }
    for (int i = avant; i < j.nbQuestions; i++) hist_.ajouter(j.questions[i].texte);
    if (gardees > 0) enregistrerHistorique(prepare_);
    rate = gardees == 0;
  }
  if (!rate) {
    if (appel_ == Appel::Aucun) echecs_ = 0;
    return;
  }
  noyau::journal.printf("Quiz : preparation ratee (%s)\n", m == Etat::Echec ? noyau::mistral::erreur() : "reponse");
  if (++echecs_ >= ECHECS_MAX) echouer(m == Etat::Echec ? noyau::mistral::erreur() : "QUESTIONS ILLISIBLES", etape_);
}

// --- Jeu ---
void JeuQuiz::poser() {
  char qui[NOM_VOIX];
  appel(partie_.auTour(), qui, sizeof(qui));
  partie_.texteQuestion(qui, texte_, sizeof(texte_));
  journaliser("question : ", texte_);
  noyau::mistral::Demande d;
  d.texte = texte_;
  d.repondre = false;  // dite telle quelle
  parle_ = entendue_ = voixFinie_ = false;
  if (!noyau::mistral::demander(MISTRAL_CLE, d)) return echouer("OCCUPE, REESSAIE", Etape::Pose);
  appel_ = Appel::Question;
  etape_ = Etape::Pose;
}

// Voix de l'appel en cours (question, verdict), jouée dès ses premiers morceaux ; true quand elle est
// toute dite. Le jugement est lu dès que la réponse écrite arrive.
bool JeuQuiz::suivreVoix() {
  using noyau::mistral::Etat;
  if (appel_ != Appel::Aucun) {
    const Etat m = noyau::mistral::etat();  // lu avant la voix : Fait = tout est arrivé
    if (appel_ == Appel::Jugement && !verdictLu_ && noyau::mistral::repondu()) lireJugement();
    if (m == Etat::Echec) {
      const Appel appel = appel_;
      appel_ = Appel::Aucun;
      // Verdict déjà compté (ou réponse ratée déjà comptée) : on passe, sans redemander
      if (appel == Appel::Rate || (appel == Appel::Jugement && verdictLu_)) return true;
      // Transcription vide : même règle qu'un silence, au lieu d'un « réessayer » qui renverrait la même voix
      if (appel == Appel::Jugement && !strcmp(noyau::mistral::erreur(), "RIEN ENTENDU")) {
        rienEntendu();
        return false;
      }
      echouer(noyau::mistral::erreur(), appel == Appel::Question ? Etape::Pose : Etape::Juge);
      return false;
    }
    const bool fini = m == Etat::Fait;
    noyau::Son son;
    if (!parle_ && noyau::mistral::voix(son)) {
      parle_ = c_->audio->jouerFlux(son);
      debutVoix_ = millis();
    }
    if (parle_) c_->audio->allongerFlux(noyau::mistral::voixTrames(), fini);
    if (!fini) return false;
    if (appel_ == Appel::Jugement && !verdictLu_) {
      appel_ = Appel::Aucun;
      echouer("REPONSE ILLISIBLE", Etape::Juge);
      return false;
    }
    appel_ = Appel::Aucun;
    voixFinie_ = true;
  }
  if (!voixFinie_) return false;
  if (!parle_) return true;
  const bool lecture = c_->audio->enLecture();
  if (lecture) entendue_ = true;
  return !lecture && (entendue_ || millis() - debutVoix_ > 2000);
}

// Enregistrement en cours : arrêté quand le joueur se tait, puis jugé
void JeuQuiz::ecouter() {
  using Fin = calculs::DetecteurParole::Etat;
  while (c_->audio->enEnregistrement() && analyses_ + BLOC <= c_->audio->enregistres()) {
    const Fin f = parole_.ajouter(calculs::enDbfs(calculs::rmsCanal(voix_ + analyses_, BLOC, 1, 0)));
    analyses_ += BLOC;
    if (f == Fin::Continue) continue;
    rien_ = f == Fin::Rien;
    c_->audio->arreter();
    break;
  }
  if (c_->audio->enEnregistrement()) return;
  enregistres_ = c_->audio->enregistres();
  noyau::journal.printf("Quiz : %.1f s enregistrees, seuil %.0f dBFS\n",
                        (float)enregistres_ / noyau::Audio::FREQUENCE_VOIX, parole_.seuil());
  if (!rien_ && enregistres_ > 0) return juger();
  rienEntendu();
}

// Rien n'a été entendu (silence, ou Mistral n'a rien transcrit) : la question est redite une fois,
// puis la réponse compte comme fausse et la voix dit la bonne
void JeuQuiz::rienEntendu() {
  const quiz::Question q = partie_.question();  // rienEntendu() peut passer au tour suivant
  if (partie_.rienEntendu()) {
    noyau::journal.println("Quiz : rien entendu, question redite");
    poser();
    return;
  }
  noyau::journal.println("Quiz : rien entendu, compte faux");
  partie_.texteRate(q, texte_, sizeof(texte_));
  noyau::mistral::Demande d;
  d.texte = texte_;
  d.repondre = false;
  juste_ = false;
  verdictLu_ = true;
  parle_ = entendue_ = voixFinie_ = false;
  etape_ = Etape::Juge;
  if (noyau::mistral::demander(MISTRAL_CLE, d)) appel_ = Appel::Rate;
  else voixFinie_ = true;  // tant pis pour la phrase : on passe
}

void JeuQuiz::juger() {
  partie_.consigneJugement(consigne_, sizeof(consigne_));
  noyau::mistral::Demande d;
  d.consigne = consigne_;
  d.voix = voix_;
  d.echantillons = enregistres_;
  d.frequence = noyau::Audio::FREQUENCE_VOIX;
  d.json = true;
  d.champDit = "phrase";
  d.jetons = 200;
  d.temperature = 0.2f;
  verdictLu_ = false;
  parle_ = entendue_ = voixFinie_ = false;
  if (!noyau::mistral::demander(MISTRAL_CLE, d)) return echouer("OCCUPE, REESSAIE", Etape::Juge);
  appel_ = Appel::Jugement;
  etape_ = Etape::Juge;
}

void JeuQuiz::lireJugement() {
  bool juste = false;
  char phrase[400];
  if (!quiz::lireVerdict(noyau::mistral::reponse(), juste, phrase, sizeof(phrase))) return;
  journaliser("entendu : ", noyau::mistral::question());
  journaliser(juste ? "JUSTE : " : "FAUX : ", phrase);
  partie_.repondre(juste);
  juste_ = juste;
  verdictLu_ = true;
}

// --- Dessin ---
bool JeuQuiz::parleMaintenant() const { return parle_ && c_->audio->enLecture(); }

// Bouche : volume de la voix autour de l'échantillon qu'on entend en ce moment
void JeuQuiz::suivreBouche() {
  noyau::Son son;
  float db = calculs::DBFS_MIN;
  if (parleMaintenant() && noyau::mistral::voix(son)) {
    const uint32_t avance = son.frequence * DECALAGE_MS / 1000;
    const uint32_t position = c_->audio->positionFlux();
    if (position > avance) db = calculs::volumeAutour(son.donnees, son.trames, position - avance, son.frequence);
  }
  bouche_.avancer(db);
}

assistant::Humeur JeuQuiz::humeur() const {
  using assistant::Humeur;
  switch (etape_) {
    case Etape::Prepare: return Humeur::Reflechit;
    case Etape::Pose: return parleMaintenant() ? Humeur::Parle : Humeur::Reflechit;
    case Etape::Ecoute: return Humeur::Ecoute;
    case Etape::Juge:
      if (parleMaintenant()) return Humeur::Parle;
      return appel_ == Appel::Jugement && !noyau::mistral::entendu() ? Humeur::Transcrit : Humeur::Reflechit;
    case Etape::Pause: return juste_ ? Humeur::Attente : Humeur::Triste;
    case Etape::Erreur: return Humeur::Triste;
    default: return Humeur::Attente;
  }
}

void JeuQuiz::dessiner() {
  if (!image_) return;
  const uint32_t maintenant = millis();
  const float dt = min(0.1f, (maintenant - derniere_) / 1000.0f);
  derniere_ = maintenant;
  if (etape_ == Etape::Choix) dessinerChoix();
  else if (etape_ == Etape::Fin) dessinerFin();
  else {
    float micros = 0;  // ondes de la LED à l'écoute
    if (etape_ == Etape::Ecoute) {
      float gauche, droite;
      c_->audio->niveaux(gauche, droite);
      micros = constrain((max(gauche, droite) + 70.0f) / 60.0f, 0.0f, 1.0f);
    }
    dessin_.dessiner(toile_, humeur(), (maintenant - debut_) / 1000.0f, dt, bouche_.ouverture, micros);
    bande();
  }
  c_->ecran->envoyerImage(image_);
}

void JeuQuiz::centrer(int16_t y, const char* texte, uint16_t couleur, uint8_t taille) {
  toile_.setTextSize(taille);
  toile_.setTextColor(couleur);
  toile_.setCursor((noyau::Ecran::LARGEUR - toile_.largeurTexte(texte)) / 2 + 1, y);
  toile_.print(texte);
}

// Écran de choix : le joueur qui choisit, sa thématique puis son âge (la ligne en cours a ses flèches)
void JeuQuiz::dessinerChoix() {
  toile_.fillScreen(0);
  const int j = partie_.choisit();
  if (j < 0) return;
  const quiz::Joueur& p = partie_.joueur(j);
  const uint16_t couleur = COULEURS[borne(p.numero)];
  centrer(4, "QUIZ", JAUNE, 2);
  char ligne[24];
  if (partie_.choixNom()) snprintf(ligne, sizeof(ligne), "JOUEUR %s", NOMS[borne(p.numero)]);
  else affiche(j, ligne, sizeof(ligne));
  centrer(26, ligne, couleur);
  int16_t yFleches = 56;
  if (partie_.choixNom()) {
    centrer(46, "QUI ES-TU ?", GRIS);
    if (partie_.nomJoueur(j)) affiche(j, ligne, sizeof(ligne));
    else strlcpy(ligne, "INVITE", sizeof(ligne));
    centrerAuto(56, ligne, BLANC);
  } else {
    const bool age = partie_.choixNiveau();
    centrer(46, "THEME", GRIS);
    centrer(56, quiz::nom(p.theme), age ? GRIS : BLANC, 2);
    centrer(78, "AGE", GRIS);
    centrer(88, quiz::nom(p.niveau), age ? BLANC : GRIS, 2);
    if (age) yFleches = 88;
  }
  toile_.setTextSize(2);
  toile_.setTextColor(couleur);
  toile_.setCursor(0, yFleches);
  toile_.print('<');
  toile_.setCursor(noyau::Ecran::LARGEUR - 11, yFleches);
  toile_.print('>');
  centrer(114, "VALIDER = OK", GRIS);
}

// Texte au centre, grand s'il tient entre les flèches, sinon petit (prénoms longs)
void JeuQuiz::centrerAuto(int16_t y, const char* texte, uint16_t couleur) {
  if (strlen(texte) * 12 <= 100) centrer(y, texte, couleur, 2);
  else centrer(y + 4, texte, couleur, 1);
}

// Classement : du premier au dernier, ex aequo au même rang
void JeuQuiz::dessinerFin() {
  toile_.fillScreen(0);
  centrer(4, "CLASSEMENT", JAUNE, 2);
  int16_t y = 28;
  for (int r = 1; r <= partie_.nbJoueurs(); r++)
    for (int j = 0; j < partie_.nbJoueurs(); j++) {
      if (partie_.rang(j) != r) continue;
      const quiz::Joueur& p = partie_.joueur(j);
      char qui[24], ligne[40];
      affiche(j, qui, sizeof(qui));
      snprintf(ligne, sizeof(ligne), "%d %s %d", r, qui, p.score);
      centrerAuto(y, ligne, COULEURS[borne(p.numero)]);
      y += 20;
    }
  centrer(114, "VALIDER = ACCUEIL", GRIS);
}

// Points de chaque joueur : un carré à sa couleur et son score
void JeuQuiz::scores(int16_t y) {
  const int nb = partie_.nbJoueurs();
  const int16_t x0 = (noyau::Ecran::LARGEUR - nb * 32) / 2;
  toile_.setTextSize(1);
  for (int j = 0; j < nb; j++) {
    const quiz::Joueur& p = partie_.joueur(j);
    const int16_t x = x0 + j * 32 + 8;
    toile_.fillRect(x, y + 1, 6, 6, COULEURS[borne(p.numero)]);
    toile_.setTextColor(BLANC);
    toile_.setCursor(x + 9, y);
    toile_.print(p.score);
  }
}

// Bande de texte sous la LED : ce qu'il faut faire, à qui le tour, les points
void JeuQuiz::bande() {
  const int tour = partie_.auTour();
  const uint8_t numero = tour >= 0 ? borne(partie_.joueur(tour).numero) : 0;
  switch (etape_) {
    case Etape::Accueil: {
      centrer(109, "VALIDER = JOUER", BLANC);
      int nb = 0;
      for (uint8_t j = 1; j <= noyau::Reseau::MAX_JOUEURS; j++) nb += c_->reseau->connecte(j);
      if (nb == 0) {
        centrer(119, "CONNECTE UN TELEPHONE", ORANGE);
        break;
      }
      int16_t x = (noyau::Ecran::LARGEUR - nb * 10) / 2 + 2;
      for (uint8_t j = 1; j <= noyau::Reseau::MAX_JOUEURS; j++)
        if (c_->reseau->connecte(j)) {
          toile_.fillRect(x, 120, 6, 6, COULEURS[j]);
          x += 10;
        }
      break;
    }
    case Etape::Prepare:
      centrer(109, "JE PREPARE", ORANGE);
      centrer(119, "LES QUESTIONS...", ORANGE);
      break;
    case Etape::Pose: {
      char qui[24], ligne[40];
      affiche(tour, qui, sizeof(qui));
      qui[14] = '\0';  // la ligne tient sur 21 lettres
      snprintf(ligne, sizeof(ligne), "%s  Q%d/%d", qui, partie_.numeroQuestion() + 1, quiz::QUESTIONS);
      centrer(109, ligne, COULEURS[numero]);
      scores(119);
      break;
    }
    case Etape::Ecoute: {
      centrer(109, "REPONDS !", COULEURS[numero]);
      toile_.drawRect(13, 119, 102, 6, GRIS);  // temps écoulé
      const int16_t temps = (int16_t)(c_->audio->enregistres() * 100 / ECHANTILLONS);
      if (temps > 0) toile_.fillRect(14, 120, min<int16_t>(temps, 100), 4, BLANC);
      break;
    }
    case Etape::Juge:
    case Etape::Pause:
      if (!verdictLu_) centrer(109, "JE REFLECHIS...", ORANGE);
      else centrer(109, juste_ ? "JUSTE !" : "FAUX", juste_ ? VERT : ROUGE);
      scores(119);
      break;
    case Etape::Erreur:
      centrer(109, erreur_, ORANGE);
      centrer(119, "VALIDER = REESSAYER", GRIS);
      break;
    default: break;
  }
}
