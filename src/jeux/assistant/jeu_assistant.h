#pragma once
// ASSISTANT (assistant vocal, PLAN.md étape 16).
// Valider (téléphone, télécommande) ou BOOT : enregistre la voix jusqu'au silence (10 s au plus,
// Valider coupe aussi), que la carte envoie elle-même à Mistral (noyau/mistral.h, clé MISTRAL_CLE à la
// compilation). La réponse est dite sur le haut-parleur dès ses premiers morceaux. À l'écran, une LED
// à visage (dessin_led.h) écoute, réfléchit et parle, la bouche suivant le volume de la voix jouée ;
// une bande de texte en bas dit quoi faire. Question et réponse sont écrites dans le journal.
// La conversation est gardée tant que l'écran reste ouvert. Valider pendant la réponse : nouvelle
// question.
#include "calculs.h"
#include "dessin_led.h"
#include "jeu.h"
#include "toile.h"

class JeuAssistant : public noyau::Jeu {
 public:
  JeuAssistant() : toile_(noyau::Ecran::LARGEUR, noyau::Ecran::HAUTEUR) {}
  void init(noyau::Contexte& contexte) override;
  void evenement(const noyau::Evenement& evenement) override;
  void actualiser(uint32_t dtMs) override;
  void dessiner() override;
  void fin() override;
  bool pleinEcran() const override { return true; }

 private:
  static constexpr uint32_t DUREE_S = 10;  // au plus
  static constexpr uint32_t ECHANTILLONS = DUREE_S * noyau::Audio::FREQUENCE_VOIX;
  static constexpr uint32_t BLOC = noyau::Audio::FREQUENCE_VOIX / 10;  // 100 ms
  static constexpr uint32_t DECALAGE_MS = 40;  // le mélangeur est en avance sur le haut-parleur (tampons I2S)
  enum class Etat : uint8_t { Attente, Enregistre, Demande, Texte, Erreur, Echec };

  void ecouter();
  void envoyer();
  void suivreDemande();
  void journaliser();
  void echouer(const char* motif);
  void suivreBouche();
  bool parleMaintenant() const;
  assistant::Humeur humeur() const;
  void bande();
  void centrer(int16_t y, const char* texte, uint16_t couleur);

  noyau::Contexte* c_ = nullptr;
  int16_t* voix_ = nullptr;  // enregistrement, dans l'arène
  Etat etat_ = Etat::Attente;
  calculs::DetecteurParole parole_;
  uint32_t analyses_ = 0;  // échantillons déjà donnés au détecteur
  bool rien_ = false;      // personne n'a parlé : rien n'est envoyé
  char erreur_[22] = "";
  bool ecrit_ = false;  // question et réponse déjà écrites dans le journal
  bool parle_ = false;  // la voix de la réponse est lancée
  noyau::Toile toile_;
  uint16_t* image_ = nullptr;  // dans l'arène
  assistant::DessinLed dessin_;
  calculs::Bouche bouche_;
  uint32_t debut_ = 0, derniere_ = 0;  // ms : ouverture de l'écran, image précédente
};
