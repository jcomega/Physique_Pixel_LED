#pragma once
// Jeu « Pixel Road » (étape 10) : conduire une voiture vue de dessus dans un monde procédural
// infini (lib/pixelroad) et ramasser un maximum de pièces avant la fin du chrono.
//   1. Choix des commandes pour la manche (le nouveau monde en fond) : ◀ ▶ flèches des
//      téléphones ou inclinaison de la table, Valider = jouer.
//   2. Chaque joueur connecté (J1 -> J4) à son tour, voiture à sa couleur, même monde pour
//      tous : le chrono de 60 s part à sa première accélération. Flèches de SON téléphone
//      gardées enfoncées (▲ accélère, ▼ freine puis recule, ◀ ▶ tournent) ou inclinaison
//      (conduite absolue : la voiture va vers le côté le plus bas de l'écran). En mode flèches, un
//      joueur à la télécommande conduit avec ses joysticks, comme une voiture radiocommandée
//      (gauche vertical = gaz, droit horizontal = volant, levier vers le haut = turbo). Son Valider,
//      BOOT ou une tape sur le plateau, juste après un choc = dépannage gratuit sur une route dégagée proche.
//      Téléphone déconnecté = abandon (0 point).
//   3. Fin du tour : score 3 s (Valider pour passer), applaudissements.
//   4. Classement aux points (égalité : distance), applaudissements pour le gagnant ;
//      Valider = nouvelle manche (nouveau monde), dé = rechoisir les commandes.
// Sans téléphone : un seul tour à l'inclinaison, BOOT pour valider.
// Sons (mélangeur) : moteur en boucle pendant le tour (voix 1, plus aigu avec la vitesse),
// collision aux chocs qui coûtent du temps et test au dépannage (voix 2) ; voix 0 : coin01 à
// chaque pièce, applause, laser1 dans le choix.
// Carte fixe (nord en haut), caméra centrée sur la voiture. Image entière préparée en mémoire
// (tuiles du décor + pièces + voiture + texte), puis envoyée d'un coup (pleinEcran()).
// Mesures sur le port série toutes les 2 s.
#include "camera.h"
#include "effets.h"
#include "jeu.h"
#include "nuit.h"
#include "toile.h"
#include "tour.h"
#include "tuiles.h"

class JeuPixelRoad : public noyau::Jeu {
 public:
  JeuPixelRoad() : toile_(noyau::Ecran::LARGEUR, noyau::Ecran::HAUTEUR) {}

  void init(noyau::Contexte& contexte) override;
  void evenement(const noyau::Evenement& evenement) override;
  void actualiser(uint32_t dtMs) override;
  void dessiner() override;
  void fin() override;
  bool pleinEcran() const override { return true; }

 private:
  enum class Phase : uint8_t { Choix, Course, FinTour, Classement };
  static constexpr uint8_t MAX_JOUEURS = noyau::Reseau::MAX_JOUEURS;

  // Déroulement
  void nouveauMonde();
  void preparerDepart();
  void annoncerChoix();
  void nouvelleManche();
  void commencerTour();
  void terminerTour(bool abandon);
  void annoncerClassement();
  void trierClassement(int ordre[]) const;
  uint8_t joueurDuTour() const { return participants_[indiceTour_]; }
  pixelroad::Commande lireCommande() const;

  // Dessin
  void preparerTuiles();
  void assembler(int32_t ox, int32_t oy);
  void dessinerPieces(int32_t ox, int32_t oy);
  void dessinerPoussiere(int32_t ox, int32_t oy);
  // Voiture en (x, y, angle) du monde ; echelle 1 = 12 x 6 px ; couleur (r, g, b) de la carrosserie
  // toit : couleur (r, g, b) du toit, sinon la carrosserie éclaircie
  void dessinerVoiture(int32_t ox, int32_t oy, float x, float y, float angle, float echelle, const uint8_t* couleur,
                       const uint8_t* toit = nullptr);
  void dessinerPolice(int32_t ox, int32_t oy);
  void actualiserPolice(float dt);
  void dessinerTrafic(int32_t ox, int32_t oy);
  void dessinerPhares(int32_t ox, int32_t oy);
  void dessinerAnnonces(int32_t ox, int32_t oy);
  void dessinerFleche(int32_t ox, int32_t oy);
  void chercherPiece();
  void dessinerCourse();
  void dessinerChoix();
  void dessinerClassement();
  void cadre(int16_t y, int16_t hauteur);
  void texteCentre(int16_t y, const char* texte, uint16_t couleur);
  void journal();

  noyau::Contexte* c_ = nullptr;
  pixelroad::Monde monde_;
  pixelroad::Tour tour_;
  pixelroad::Trafic trafic_;        // voitures autour du joueur (obstacles du tour)
  pixelroad::Police police_;        // patrouilles, seulement la nuit
  bool sirene_ = false;             // sirène en cours (voix 3)
  pixelroad::Tuiles tuiles_;
  pixelroad::Camera camera_;        // regarde devant la voiture, tremble aux chocs
  pixelroad::Traces traces_;        // traces de pneus peintes dans les tuiles
  pixelroad::Poussiere poussiere_;  // particules derrière la voiture
  pixelroad::Annonces annonces_;    // textes des bonus (« +3s +1 », « -2s »)
  pixelroad::Piece cible_;          // pièce la plus proche (flèche)
  bool cibleValide_ = false;
  pixelroad::RecherchePiece recherche_;  // une rangée de cases par image
  int piecesVisibles_ = 0;          // pièces dessinées à l'écran (pas de flèche s'il y en a)
  noyau::Toile toile_;
  uint16_t* image_ = nullptr;
  float temps_ = 0;          // secondes depuis le début (animations)
  float finDepannage_ = -1;  // « Depannage » affiché jusqu'à ce temps

  Phase phase_ = Phase::Choix;
  bool parInclinaison_ = false;             // commandes de la manche
  bool nuit_ = false;                       // manche de nuit (dé sur l'écran de choix)
  uint8_t participants_[MAX_JOUEURS] = {};  // numéros des joueurs (0 = sans téléphone)
  int points_[MAX_JOUEURS] = {};
  float distances_[MAX_JOUEURS] = {};
  bool abandons_[MAX_JOUEURS] = {};
  int nbParticipants_ = 0, indiceTour_ = 0;
  uint32_t finPhase_ = 0;           // millis : fin de l'affichage du score du tour
  uint32_t secondesAnnoncees_ = 0;  // chrono envoyé aux téléphones

  noyau::Son sonPiece_, sonTemps_, sonVictoire_, sonArrivee_, sonFleche_, sonMoteur_, sonCollision_, sonDepannage_, sonSirene_;

  // Mesures (remises à zéro toutes les 2 s)
  uint32_t debutMesure_ = 0, nbImages_ = 0;
  uint32_t usTuiles_ = 0, usUrgence_ = 0, nbUrgences_ = 0, finiesAvant_ = 0;
  uint32_t usAssemblage_ = 0, usEnvoi_ = 0;
  uint32_t usRechercheMax_ = 0;  // recherche de la pièce la plus proche, par image (journal)
  uint32_t usTuilesMax_ = 0;     // préparation des tuiles la plus longue sur une image (journal)
  uint32_t usTrafic_ = 0, usTraficMax_ = 0;  // trafic (calcul), total et plus long sur une image
  uint32_t usPolice_ = 0, usPoliceMax_ = 0;  // police (calcul), idem
};
