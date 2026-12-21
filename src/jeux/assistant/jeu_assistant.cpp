#include "jeu_assistant.h"

#include "journal.h"
#include "mistral.h"
#include "texte.h"

#ifndef MISTRAL_CLE
#define MISTRAL_CLE ""  // secrets.ini sans clé : l'écran dit qu'elle manque
#endif

void JeuAssistant::init(noyau::Contexte& contexte) {
  c_ = &contexte;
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
  nbLignes_ = 0;
  parle_ = false;
  if (noyau::mistral::demander(MISTRAL_CLE, voix_, n, noyau::Audio::FREQUENCE_VOIX)) etat_ = Etat::Demande;
  else echouer("OCCUPE, REESSAIE");  // la question d'avant n'est pas finie
}

// Le texte s'affiche dès qu'il arrive ; la voix commence à ses premiers morceaux
void JeuAssistant::suivreDemande() {
  if (nbLignes_ == 0 && noyau::mistral::repondu()) preparerTexte();
  const noyau::mistral::Etat m = noyau::mistral::etat();  // lu avant la voix : Fait = tout est arrivé
  if (m == noyau::mistral::Etat::Echec) {
    echouer(noyau::mistral::erreur());
    return;
  }
  const bool fini = m == noyau::mistral::Etat::Fait;
  if (fini && nbLignes_ == 0) preparerTexte();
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

// Question (3 lignes au plus), une ligne vide, puis la réponse
void JeuAssistant::preparerTexte() {
  char texte[600];
  formats::sansAccents(noyau::mistral::question(), texte, sizeof(texte));
  noyau::journal.printf("Assistant : question : %s\n", texte);
  nbQuestion_ = formats::couperLignes(texte, lignes_, LIGNES_QUESTION);
  lignes_[nbQuestion_][0] = '\0';
  formats::sansAccents(noyau::mistral::reponse(), texte, sizeof(texte));
  noyau::journal.printf("Assistant : reponse : %s\n", texte);
  nbLignes_ = nbQuestion_ + 1;
  nbLignes_ += formats::couperLignes(texte, lignes_ + nbLignes_, MAX_LIGNES - nbLignes_);
}

void JeuAssistant::centrer(int16_t y, const char* texte, uint16_t couleur) {
  auto& g = c_->ecran->gfx();
  g.setTextColor(couleur);
  g.setCursor((noyau::Ecran::LARGEUR - 6 * (int16_t)strlen(texte)) / 2, y);
  g.print(texte);
}

void JeuAssistant::dessiner() {
  auto& g = c_->ecran->gfx();
  const uint16_t blanc = g.color565(255, 255, 255), cyan = g.color565(0, 255, 255), gris = g.color565(110, 110, 110);
  const uint16_t vert = g.color565(0, 255, 0), rouge = g.color565(255, 0, 0), orange = g.color565(255, 140, 0);
  g.setTextSize(1);
  if (etat_ == Etat::Texte || (etat_ == Etat::Demande && nbLignes_ > 0)) {
    for (int i = 0; i < nbLignes_; i++) {
      g.setTextColor(i < nbQuestion_ ? cyan : blanc);
      g.setCursor(1, 4 + 10 * i);
      g.print(lignes_[i]);
    }
    return;
  }
  centrer(6, "ASSISTANT", cyan);
  switch (etat_) {
    case Etat::Attente:
      centrer(50, "VALIDER", blanc);
      centrer(62, "POUR PARLER", blanc);
      break;
    case Etat::Enregistre: {
      centrer(34, "PARLE !", rouge);
      float gauche, droite;
      c_->audio->niveaux(gauche, droite);
      const int16_t niveau = constrain((int16_t)((max(gauche, droite) + 70.0f) * 100 / 60), 0, 100);
      if (niveau > 0) g.fillRect(14, 52, niveau, 12, vert);
      g.drawRect(13, 78, 102, 6, gris);  // temps écoulé
      const int16_t temps = (int16_t)(c_->audio->enregistres() * 100 / ECHANTILLONS);
      if (temps > 0) g.fillRect(14, 79, temps, 4, blanc);
      break;
    }
    case Etat::Demande:
      centrer(56, noyau::mistral::entendu() ? "JE REFLECHIS..." : "J'ECOUTE...", orange);
      break;
    case Etat::Texte:
      break;  // affiché plus haut
    case Etat::Erreur:
      centrer(50, erreur_, orange);
      centrer(70, "VALIDER = ENCORE", gris);
      break;
    case Etat::Echec:
      centrer(56, "MICROS ABSENTS", rouge);
      break;
  }
}
