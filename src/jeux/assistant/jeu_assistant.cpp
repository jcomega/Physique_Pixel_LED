#include "jeu_assistant.h"

#include "calculs.h"
#include "journal.h"

#ifndef OTA_MDP
#define OTA_MDP ""  // secrets.ini absent : aucun Mac accepté
#endif

void JeuAssistant::init(noyau::Contexte& contexte) {
  c_ = &contexte;
  voix_ = c_->arene->allouer<int16_t>(ECHANTILLONS);
  reponse_ = c_->arene->allouer<uint8_t>(REPONSE_MAX);
  if (!voix_ || !reponse_ || !c_->audio->microsOk()) etat_ = Etat::Echec;
  serveur_.begin();
  c_->reseau->texteTous("Assistant : Valider, puis parler pendant 5 secondes");
}

void JeuAssistant::fin() {
  c_->audio->arreter();
  // L'enregistrement écrit dans l'arène, qui va être réutilisée : on attend qu'il s'arrête
  const uint32_t debut = millis();
  while (c_->audio->enEnregistrement() && millis() - debut < 500) delay(1);
  mac_.stop();
  serveur_.end();
}

void JeuAssistant::evenement(const noyau::Evenement& e) {
  using noyau::TypeEvenement;
  if (e.type != TypeEvenement::Valider && e.type != TypeEvenement::Bouton) return;
  if (etat_ != Etat::Attente && etat_ != Etat::Parle && etat_ != Etat::Erreur && etat_ != Etat::SansMac) return;
  if (c_->audio->enregistrer(voix_, ECHANTILLONS)) etat_ = Etat::Enregistre;  // coupe la réponse en cours
}

// Le Mac se connecte, donne le mot de passe, puis envoie la voix de la réponse
void JeuAssistant::ecouterMac() {
  if (serveur_.hasClient()) {
    NetworkClient nouveau = serveur_.accept();
    if (mac_.connected() && macAccepte_) {
      nouveau.stop();  // un seul Mac à la fois
    } else {
      mac_.stop();
      mac_ = nouveau;
      macAccepte_ = false;
      connexion_ = millis();
      longueurLigne_ = 0;
    }
  }
  if (!mac_.connected()) {
    if (macAccepte_) noyau::journal.println("Assistant : Mac parti");
    macAccepte_ = false;
    return;
  }
  if (!macAccepte_ && millis() - connexion_ > 3000) {
    mac_.stop();
    return;
  }
  while (mac_.available() > 0) {
    if (etat_ == Etat::Recoit) {
      recevoirVoix();
      return;
    }
    const int c = mac_.read();
    if (c < 0) return;
    if (c != '\n') {
      if (longueurLigne_ + 1 < sizeof(ligne_)) ligne_[longueurLigne_++] = (char)c;
      continue;
    }
    ligne_[longueurLigne_] = '\0';
    longueurLigne_ = 0;
    traiterLigne();
    if (!mac_.connected()) return;
  }
}

void JeuAssistant::traiterLigne() {
  if (!macAccepte_) {
    macAccepte_ = strlen(OTA_MDP) > 0 && strcmp(ligne_, "PIXELLED " OTA_MDP) == 0;
    noyau::journal.printf("Assistant : Mac %s\n", macAccepte_ ? "relie" : "refuse (mot de passe)");
    if (macAccepte_) mac_.print("OK\n");
    else mac_.stop();
    return;
  }
  unsigned long frequence = 0, taille = 0;
  if (sscanf(ligne_, "VOIX %lu %lu", &frequence, &taille) == 2) {
    if (taille == 0 || taille > REPONSE_MAX || frequence < 8000 || frequence > 48000) {
      mac_.stop();  // impossible de sauter la voix : on coupe
      return;
    }
    // Réponse arrivée trop tard : on coupe aussi (le Mac se reconnecte)
    if (etat_ != Etat::Reflechit) {
      mac_.stop();
      return;
    }
    frequence_ = frequence;
    taille_ = taille;
    recus_ = 0;
    depuis_ = millis();
    etat_ = Etat::Recoit;
    return;
  }
  if (etat_ == Etat::Reflechit && strncmp(ligne_, "ERREUR ", 7) == 0) {
    noyau::journal.printf("Assistant : %s\n", ligne_);
    strlcpy(erreur_, ligne_ + 7, sizeof(erreur_));
    etat_ = Etat::Erreur;
  }
}

// Voix de la réponse, en morceaux (au plus RECEPTION_PAR_IMAGE octets par image), puis jouée
void JeuAssistant::recevoirVoix() {
  uint32_t cetteImage = 0;
  while (recus_ < taille_ && cetteImage < RECEPTION_PAR_IMAGE && mac_.available() > 0) {
    const int n = mac_.read(reponse_ + recus_, taille_ - recus_);
    if (n <= 0) break;
    recus_ += n;
    cetteImage += n;
  }
  if (recus_ < taille_) return;
  noyau::Son son;
  son.donnees = reinterpret_cast<const int16_t*>(reponse_);
  son.trames = taille_ / 2;
  son.frequence = frequence_;
  son.canaux = 1;
  noyau::journal.printf("Assistant : reponse de %.1f s\n", (float)son.trames / son.frequence);
  c_->audio->jouer(son);
  depuis_ = millis();
  etat_ = Etat::Parle;
}

void JeuAssistant::envoyerVoix() {
  constexpr uint32_t TOTAL = ECHANTILLONS * 2;
  if (!macAccepte_) {
    etat_ = Etat::SansMac;
    return;
  }
  if (envoyes_ == 0) mac_.printf("VOIX %lu %lu\n", (unsigned long)noyau::Audio::FREQUENCE_VOIX, (unsigned long)TOTAL);
  const uint32_t taille = min(OCTETS_PAR_IMAGE, TOTAL - envoyes_);
  if (mac_.write(reinterpret_cast<const uint8_t*>(voix_) + envoyes_, taille) != taille) {
    mac_.stop();
    etat_ = Etat::SansMac;
    return;
  }
  envoyes_ += taille;
  if (envoyes_ >= TOTAL) {
    etat_ = Etat::Reflechit;
    depuis_ = millis();
    noyau::journal.println("Assistant : voix envoyee au Mac");
  }
}

void JeuAssistant::actualiser(uint32_t) {
  ecouterMac();
  if (etat_ == Etat::Enregistre && !c_->audio->enEnregistrement()) {
    int crete = 0;
    for (uint32_t i = 0; i < ECHANTILLONS; i++) crete = max(crete, abs((int)voix_[i]));
    noyau::journal.printf("Assistant : %lu echantillons, niveau %.1f dBFS, crete %d\n",
                          (unsigned long)c_->audio->enregistres(),
                          calculs::enDbfs(calculs::rmsCanal(voix_, ECHANTILLONS, 1, 0)), crete);
    envoyes_ = 0;
    etat_ = Etat::Envoie;
  }
  if (etat_ == Etat::Envoie) envoyerVoix();
  if ((etat_ == Etat::Reflechit || etat_ == Etat::Recoit) && (!macAccepte_ || millis() - depuis_ > DELAI_REPONSE_MS)) {
    mac_.stop();
    etat_ = Etat::SansMac;
  }
  if (etat_ == Etat::Parle && millis() - depuis_ > DEPART_SON_MS && !c_->audio->enLecture()) etat_ = Etat::Attente;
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
    case Etat::Envoie:
      centrer(56, "ENVOI...", orange);
      break;
    case Etat::Reflechit:
    case Etat::Recoit:
      centrer(56, "JE REFLECHIS...", orange);
      break;
    case Etat::Parle:
      centrer(56, "JE PARLE", vert);
      break;
    case Etat::Erreur:
      centrer(50, erreur_, orange);
      centrer(70, "VALIDER = ENCORE", gris);
      break;
    case Etat::SansMac:
      centrer(50, "PAS DE MAC", rouge);
      centrer(70, "VALIDER = ENCORE", gris);
      break;
    case Etat::Echec:
      centrer(56, "MICROS ABSENTS", rouge);
      break;
  }
  centrer(114, macAccepte_ ? "MAC RELIE" : "MAC NON RELIE", macAccepte_ ? vert : gris);
}
