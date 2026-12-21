#pragma once
// ASSISTANT (assistant vocal, PLAN.md étape 16).
// Valider (téléphone, télécommande) ou BOOT : enregistre la voix jusqu'au silence (10 s au plus,
// Valider coupe aussi), que la carte envoie elle-même à Mistral (noyau/mistral.h, clé MISTRAL_CLE à la compilation). La question comprise et la réponse
// s'affichent, et la réponse est dite sur le haut-parleur dès ses premiers morceaux.
// La conversation est gardée tant que l'écran reste ouvert. Valider pendant la réponse : nouvelle
// question.
#include "calculs.h"
#include "jeu.h"

class JeuAssistant : public noyau::Jeu {
 public:
  void init(noyau::Contexte& contexte) override;
  void evenement(const noyau::Evenement& evenement) override;
  void actualiser(uint32_t dtMs) override;
  void dessiner() override;
  void fin() override;

 private:
  static constexpr uint32_t DUREE_S = 10;  // au plus
  static constexpr uint32_t ECHANTILLONS = DUREE_S * noyau::Audio::FREQUENCE_VOIX;
  static constexpr uint32_t BLOC = noyau::Audio::FREQUENCE_VOIX / 10;  // 100 ms
  static constexpr int LARGEUR_LIGNE = 21;  // caractères de 6 px sur 128 px
  static constexpr int MAX_LIGNES = 12, LIGNES_QUESTION = 3;
  enum class Etat : uint8_t { Attente, Enregistre, Demande, Texte, Erreur, Echec };

  void ecouter();
  void envoyer();
  void suivreDemande();
  void preparerTexte();
  void echouer(const char* motif);
  void centrer(int16_t y, const char* texte, uint16_t couleur);

  noyau::Contexte* c_ = nullptr;
  int16_t* voix_ = nullptr;  // enregistrement, dans l'arène
  Etat etat_ = Etat::Attente;
  calculs::DetecteurParole parole_;
  uint32_t analyses_ = 0;  // échantillons déjà donnés au détecteur
  bool rien_ = false;      // personne n'a parlé : rien n'est envoyé
  char erreur_[22] = "";
  char lignes_[MAX_LIGNES][LARGEUR_LIGNE + 1] = {};  // question puis réponse
  int nbLignes_ = 0, nbQuestion_ = 0;                // 0 ligne : pas encore de réponse à montrer
  bool parle_ = false;                               // la voix de la réponse est lancée
};
