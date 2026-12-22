#pragma once
// QUIZ (quiz parlé, PLAN.md étape 17). Logique dans lib/quiz (testée sur le Mac), appels à Mistral par
// noyau/mistral.h (une demande à la fois), LED à visage de l'assistant (../assistant/dessin_led.h).
// Accueil (Valider : les joueurs connectés jouent) -> chacun choisit sa thématique puis son âge
// (flèches gauche / droite, Valider) -> questions préparées par l'IA pendant les choix des autres
// (proposées puis vérifiées) -> chacun son tour : la question est dite, l'écoute démarre seule, la
// réponse parlée est jugée et le verdict dit -> classement avec applaudissements, Valider = retour à l'accueil.
// Rien entendu : la question est redite une fois, puis elle compte comme fausse.
#include "../assistant/dessin_led.h"
#include "calculs.h"
#include "jeu.h"
#include "mistral.h"
#include "quiz.h"
#include "toile.h"

class JeuQuiz : public noyau::Jeu {
 public:
  JeuQuiz() : toile_(noyau::Ecran::LARGEUR, noyau::Ecran::HAUTEUR) {}
  void init(noyau::Contexte& contexte) override;
  void evenement(const noyau::Evenement& evenement) override;
  void actualiser(uint32_t dtMs) override;
  void dessiner() override;
  void fin() override;
  bool pleinEcran() const override { return true; }

 private:
  static constexpr uint32_t DUREE_S = 10;  // écoute au plus
  static constexpr uint32_t ECHANTILLONS = DUREE_S * noyau::Audio::FREQUENCE_VOIX;
  static constexpr uint32_t BLOC = noyau::Audio::FREQUENCE_VOIX / 10;  // 100 ms
  static constexpr uint32_t DECALAGE_MS = 40;  // le mélangeur est en avance sur le haut-parleur
  static constexpr uint32_t PAUSE_MS = 800;    // après le verdict, avant la question suivante
  static constexpr int ECHECS_MAX = 3;         // préparations ratées de suite avant d'afficher l'erreur

  // Étape du jeu ; l'appel à Mistral en cours est dans appel_
  enum class Etape : uint8_t { Accueil, Choix, Prepare, Pose, Ecoute, Juge, Pause, Fin, Erreur };
  enum class Appel : uint8_t { Aucun, Preparation, Verification, Question, Jugement, Rate };

  void commencer();
  void chargerHistorique(int j);
  void enregistrerHistorique(int j);
  void preparer();
  void finirPreparation();
  void poser();
  bool suivreVoix();
  void ecouter();
  void rienEntendu();
  void juger();
  void lireJugement();
  void apresVoix();
  void echouer(const char* motif, Etape reprise);
  void suivreBouche();
  bool parleMaintenant() const;
  assistant::Humeur humeur() const;

  void appel(int j, char* sortie, size_t taille) const;       // « Alice » ou « Joueur bleu » (pour la voix)
  void affiche(int j, char* sortie, size_t taille) const;     // pour l'écran : sans accent, en majuscules
  void centrerAuto(int16_t y, const char* texte, uint16_t couleur);
  void dessinerChoix();
  void dessinerFin();
  void bande();
  void scores(int16_t y);
  void centrer(int16_t y, const char* texte, uint16_t couleur, uint8_t taille = 1);

  noyau::Contexte* c_ = nullptr;
  quiz::Partie partie_;
  quiz::Historique hist_;      // questions déjà posées pour le thème et l'âge du joueur en préparation
  char fichier_[8192];         // texte de l'historique, lu et écrit sur la carte SD
  quiz::Noms noms_;  // joueurs.txt de la carte SD (jamais dans git)
  Etape etape_ = Etape::Accueil;
  Etape reprise_ = Etape::Accueil;  // après une erreur, Valider reprend ici
  Appel appel_ = Appel::Aucun;
  int prepare_ = -1;  // joueur dont les questions sont en préparation
  int echecs_ = 0;
  quiz::Question proposees_[quiz::PROPOSEES];
  int nbProposees_ = 0;
  char consigne_[noyau::mistral::CONSIGNE_MAX];
  char texte_[noyau::mistral::TEXTE_LONG];
  char erreur_[22] = "";

  int16_t* voix_ = nullptr;  // enregistrement, dans l'arène
  uint32_t enregistres_ = 0;
  calculs::DetecteurParole parole_;
  uint32_t analyses_ = 0;
  bool rien_ = false;
  bool parle_ = false;      // la voix est lancée
  bool entendue_ = false;   // la lecture a commencé (enLecture() vu à true)
  bool voixFinie_ = false;  // toute la voix est arrivée
  uint32_t debutVoix_ = 0;  // ms : voix lancée
  bool juste_ = false;      // dernier verdict
  bool verdictLu_ = false;
  uint32_t debutPause_ = 0;

  noyau::Son sonFleche_, sonVictoire_;
  noyau::Toile toile_;
  uint16_t* image_ = nullptr;  // dans l'arène
  assistant::DessinLed dessin_;
  calculs::Bouche bouche_;
  uint32_t debut_ = 0, derniere_ = 0;
};
