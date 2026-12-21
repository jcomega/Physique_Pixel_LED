#include "jeu_assistant.h"

#include "journal.h"
#include "mistral.h"
#include "texte.h"

#ifndef MISTRAL_CLE
#define MISTRAL_CLE ""  // secrets.ini sans clé : l'écran dit qu'elle manque
#endif

void JeuAssistant::init(noyau::Contexte& contexte) {
  c_ = &contexte;
  image_ = c_->arene->allouer<uint16_t>((size_t)noyau::Ecran::LARGEUR * noyau::Ecran::HAUTEUR);
  toile_.attacher(image_);
  dessin_.preparer();
  debut_ = derniere_ = millis();
  voix_ = c_->arene->allouer<int16_t>(ECHANTILLONS);
  if (!voix_ || !c_->audio->microsOk()) etat_ = Etat::Echec;
  else if (!*MISTRAL_CLE) echouer("PAS DE CLE");
  noyau::mistral::oublier();  // la conversation repart de zéro à chaque ouverture
  c_->reseau->texteTous("Assistant : Valider, puis parler");
}

void JeuAssistant::fin() {
  c_->audio->arreter();
  // L'enregistrement écrit dans l'arène, qui va être réutilisée : on attend qu'il s'arrête
  const uint32_t debut = millis();
  while (c_->audio->enEnregistrement() && millis() - debut < 500) delay(1);
  noyau::mistral::fermer();
}

void JeuAssistant::evenement(const noyau::Evenement& e) {
  using noyau::TypeEvenement;
  if (e.type != TypeEvenement::Valider && e.type != TypeEvenement::Bouton) return;
  if (etat_ == Etat::Enregistre) {
    rien_ = false;          // coupé à la main : on envoie ce qui est là
    c_->audio->arreter();
    return;
  }
  if (etat_ != Etat::Attente && etat_ != Etat::Texte && etat_ != Etat::Erreur) return;
  if (!c_->audio->enregistrer(voix_, ECHANTILLONS)) return;  // coupe la réponse en cours
  parole_ = calculs::DetecteurParole{};
  analyses_ = 0;
  rien_ = false;
  etat_ = Etat::Enregistre;
}

void JeuAssistant::echouer(const char* motif) {
  strlcpy(erreur_, motif, sizeof(erreur_));
  noyau::journal.printf("Assistant : %s\n", erreur_);
  etat_ = Etat::Erreur;
}

void JeuAssistant::actualiser(uint32_t) {
  if (etat_ == Etat::Enregistre) ecouter();
  if (etat_ == Etat::Demande) suivreDemande();
  suivreBouche();
}

// La voix est-elle en train d'être dite (elle peut continuer après la fin de la demande) ?
bool JeuAssistant::parleMaintenant() const { return parle_ && c_->audio->enLecture(); }

// Bouche : volume de la voix autour de l'échantillon qu'on entend en ce moment
void JeuAssistant::suivreBouche() {
  noyau::Son son;
  float db = calculs::DBFS_MIN;
  if (parleMaintenant() && noyau::mistral::voix(son)) {
    const uint32_t avance = son.frequence * DECALAGE_MS / 1000;
    const uint32_t position = c_->audio->positionFlux();
    if (position > avance) db = calculs::volumeAutour(son.donnees, son.trames, position - avance, son.frequence);
  }
  bouche_.avancer(db);
}

// Enregistrement en cours : arrêté quand la personne se tait, envoyé une fois arrêté
void JeuAssistant::ecouter() {
  using Fin = calculs::DetecteurParole::Etat;
  while (c_->audio->enEnregistrement() && analyses_ + BLOC <= c_->audio->enregistres()) {
    const Fin f = parole_.ajouter(calculs::enDbfs(calculs::rmsCanal(voix_ + analyses_, BLOC, 1, 0)));
    analyses_ += BLOC;
    if (f == Fin::Continue) continue;
    rien_ = f == Fin::Rien;
    c_->audio->arreter();
    break;
  }
  if (!c_->audio->enEnregistrement()) envoyer();
}

void JeuAssistant::envoyer() {
  const uint32_t n = c_->audio->enregistres();
  noyau::journal.printf("Assistant : %.1f s enregistrees, niveau %.1f dBFS, seuil %.0f\n",
                        (float)n / noyau::Audio::FREQUENCE_VOIX,
                        calculs::enDbfs(calculs::rmsCanal(voix_, n, 1, 0)), parole_.seuil());
  if (rien_ || n == 0) {
    echouer("RIEN ENTENDU");
    return;
  }
  ecrit_ = false;
  parle_ = false;
  if (noyau::mistral::demander(MISTRAL_CLE, voix_, n, noyau::Audio::FREQUENCE_VOIX)) etat_ = Etat::Demande;
  else echouer("OCCUPE, REESSAIE");  // la question d'avant n'est pas finie
}

// La voix commence à ses premiers morceaux
void JeuAssistant::suivreDemande() {
  if (!ecrit_ && noyau::mistral::repondu()) journaliser();
  const noyau::mistral::Etat m = noyau::mistral::etat();  // lu avant la voix : Fait = tout est arrivé
  if (m == noyau::mistral::Etat::Echec) {
    echouer(noyau::mistral::erreur());
    return;
  }
  const bool fini = m == noyau::mistral::Etat::Fait;
  if (fini && !ecrit_) journaliser();
  noyau::Son son;
  if (!parle_ && noyau::mistral::voix(son)) {
    parle_ = c_->audio->jouerFlux(son);
    noyau::journal.println("Assistant : la voix commence");
  }
  if (parle_) c_->audio->allongerFlux(noyau::mistral::voixTrames(), fini);
  if (!fini) return;
  if (parle_ && noyau::mistral::voix(son))
    noyau::journal.printf("Assistant : reponse de %.1f s\n", (float)son.trames / son.frequence);
  etat_ = Etat::Texte;
}

// Question comprise et réponse, dans le journal (l'écran ne les montre pas)
void JeuAssistant::journaliser() {
  char texte[600];
  formats::sansAccents(noyau::mistral::question(), texte, sizeof(texte));
  noyau::journal.printf("Assistant : question : %s\n", texte);
  formats::sansAccents(noyau::mistral::reponse(), texte, sizeof(texte));
  noyau::journal.printf("Assistant : reponse : %s\n", texte);
  ecrit_ = true;
}

void JeuAssistant::centrer(int16_t y, const char* texte, uint16_t couleur) {
  toile_.setTextColor(couleur);
  toile_.setCursor((noyau::Ecran::LARGEUR - 6 * (int16_t)strlen(texte)) / 2 + 1, y);
  toile_.print(texte);
}

assistant::Humeur JeuAssistant::humeur() const {
  using assistant::Humeur;
  switch (etat_) {
    case Etat::Enregistre: return Humeur::Ecoute;
    case Etat::Demande:
      if (parleMaintenant()) return Humeur::Parle;
      return noyau::mistral::entendu() ? Humeur::Reflechit : Humeur::Transcrit;
    case Etat::Texte: return parleMaintenant() ? Humeur::Parle : Humeur::Attente;
    case Etat::Erreur:
    case Etat::Echec: return Humeur::Triste;
    default: return Humeur::Attente;
  }
}

void JeuAssistant::dessiner() {
  if (!image_) return;
  const uint32_t maintenant = millis();
  const float dt = min(0.1f, (maintenant - derniere_) / 1000.0f);
  derniere_ = maintenant;
  float micros = 0;  // ondes de la LED à l'écoute
  if (etat_ == Etat::Enregistre) {
    float gauche, droite;
    c_->audio->niveaux(gauche, droite);
    micros = constrain((max(gauche, droite) + 70.0f) / 60.0f, 0.0f, 1.0f);
  }
  dessin_.dessiner(toile_, humeur(), (maintenant - debut_) / 1000.0f, dt, bouche_.ouverture, micros);
  bande();
  c_->ecran->envoyerImage(image_);
}

// Bande de texte en bas : ce qu'il faut faire ou ce qui se passe
void JeuAssistant::bande() {
  const auto rgb = [](uint8_t r, uint8_t g, uint8_t b) { return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)); };
  const uint16_t blanc = 0xFFFF, gris = rgb(0x88, 0x88, 0x88), rouge = rgb(0xff, 0x33, 0x33), orange = rgb(0xff, 0x99, 0x00);
  toile_.setTextSize(1);
  switch (etat_) {
    case Etat::Attente: centrer(110, "VALIDER POUR PARLER", blanc); break;
    case Etat::Enregistre: {
      centrer(109, "PARLE !", rouge);
      toile_.drawRect(13, 119, 102, 6, gris);  // temps écoulé
      const int16_t temps = (int16_t)(c_->audio->enregistres() * 100 / ECHANTILLONS);
      if (temps > 0) toile_.fillRect(14, 120, min<int16_t>(temps, 100), 4, blanc);
      break;
    }
    case Etat::Demande:
      if (!parleMaintenant()) centrer(114, noyau::mistral::entendu() ? "JE REFLECHIS..." : "J'ECOUTE...", orange);
      break;
    case Etat::Texte:
      if (!parleMaintenant()) centrer(110, "VALIDER = ENCORE", gris);
      break;
    case Etat::Erreur:
      centrer(109, erreur_, orange);
      centrer(119, "VALIDER = ENCORE", gris);
      break;
    case Etat::Echec: centrer(114, "MICROS ABSENTS", rouge); break;
  }
}
