#pragma once
// Jeu « LAVE RUSH » (étape 14 du PLAN) : survivre le plus longtemps possible en tank dans le monde de
// Pixel Road, envahi par la lave (règles et lave dans lib/laverush).
//   1. Attente (nouveau monde en fond) : Valider = jouer.
//   2. Chaque joueur connecté (J1 -> J4) à son tour, même monde : pas de chrono, 5 vies. La lave
//      commence à la première commande. Télécommande : joystick gauche vertical = avancer et
//      reculer, droit horizontal = tourner (le tank pivote sur place) ; téléphone : flèches gardées
//      enfoncées. Déconnecté = abandon.
//      Levier vers le haut = obus, levier vers le bas = mine (téléphone : Valider et dé).
//      Caisses surprises : obus, mines, cœur, recharge, méga-obus ou mitraillette, découverts en roulant dessus.
//      Coincé : bouton de la télécommande, tape sur le plateau ou BOOT = tank remis sur une route proche.
//      Après 45 s la nuit tombe et de nouveaux genres d'ennemis arrivent ; les tirs font tomber les maisons.
//      Tanks ennemis (violets) ; score = secondes de survie + 10 par ennemi détruit.
//   3. Fin du tour : score et durée 3 s (Valider pour passer) ; « NOUVEAU RECORD » et applaudissements si
//      le meilleur score (gardé dans la NVS, affiché sur l'écran d'accueil) est battu.
//   4. Classement au score ; Valider = nouvelle manche, nouveau monde.
// Sans téléphone ni télécommande : un seul tour, à l'inclinaison (le tank va vers le côté le plus bas).
// Image entière préparée en mémoire puis envoyée (pleinEcran()). Mesures sur le port série toutes les 2 s.
#include "aventure_jour.h"
#include "camera.h"
#include "chenilles.h"
#include "effets.h"
#include "jeu.h"
#include "record.h"
#include "survie.h"
#include "synthese.h"
#include "telecommande.h"
#include "toile.h"
#include "tuiles.h"

class JeuLaveRush : public noyau::Jeu {
 public:
  JeuLaveRush() : toile_(noyau::Ecran::LARGEUR, noyau::Ecran::HAUTEUR) {}

  void init(noyau::Contexte& contexte) override;
  void evenement(const noyau::Evenement& evenement) override;
  void actualiser(uint32_t dtMs) override;
  void dessiner() override;
  void fin() override;
  bool pleinEcran() const override { return true; }

 private:
  enum class Phase : uint8_t { Attente, Course, FinTour, Classement };
  static constexpr uint8_t MAX_JOUEURS = noyau::Reseau::MAX_JOUEURS;

  void nouveauMonde();
  void preparerDepart();
  void nouvelleManche();
  void commencerTour();
  void terminerTour(bool abandon);
  void annoncerClassement();
  void trierClassement(int ordre[]) const;
  uint8_t joueurDuTour() const { return participants_[indiceTour_]; }
  pixelroad::Commande lireCommande() const;
  void lireLevier();
  void depanner();
  void annoncerGenres();
  void nuit(int32_t ox, int32_t oy);  // assombrit le sol, puis les phares
  void utiliser(bool canon);  // tire ou pose une mine
  void jouerSon(const noyau::Son& son, uint8_t voix, float volume);
  void creerSonVide();
  void sonsDuCombat(uint16_t evenements, bool effetPris);
  void sonsDeLaLave(float dt);
  void dessinerMunitions();
  void flecheCaisse(int32_t ox, int32_t oy);  // vers la caisse la plus proche, si aucune n'est visible

  void preparerTuiles();
  void assembler(int32_t ox, int32_t oy);
  void cadre(int16_t y, int16_t hauteur);
  void texteCentre(int16_t y, const char* texte, uint16_t couleur);
  void journal();

  noyau::Contexte* c_ = nullptr;
  pixelroad::Monde monde_;
  laverush::Survie survie_;
  pixelroad::Tuiles tuiles_;
  pixelroad::Camera camera_;
  pixelroad::Annonces annonces_;  // contenu des caisses
  pixelroad::Poussiere poussiere_;
  laverush::TracesChenilles traces_;  // peintes dans les tuiles du sol
  noyau::Toile toile_;
  uint16_t* image_ = nullptr;
  uint16_t eau_[4] = {};   // nuances d'eau de l'image en cours
  float temps_ = 0;        // secondes depuis le début (animations)
  float chenilles_ = 0;    // px parcourus (dessin des chenilles)
  aventure::Obscurite obscurite_;  // jour / nuit, selon la durée du tour
  uint8_t genresVus_ = 1;          // un bit par laverush::Genre déjà annoncé (pas le tank ordinaire)
  uint32_t graine_ = 0;

  Phase phase_ = Phase::Attente;
  uint8_t participants_[MAX_JOUEURS] = {};  // numéros des joueurs (0 = sans téléphone)
  float durees_[MAX_JOUEURS] = {};
  int scores_[MAX_JOUEURS] = {};
  bool abandons_[MAX_JOUEURS] = {};
  laverush::Record record_;  // meilleur score, lu au lancement
  bool nouveauRecord_ = false;  // le tour qui vient de finir l'a battu
  int nbParticipants_ = 0, indiceTour_ = 0;
  uint32_t finPhase_ = 0;
  telecommande::Poussees levier_;  // une action par poussée du levier

  noyau::Son sonMoteur_, sonBrulure_, sonMort_, sonVictoire_, sonCanon_, sonTirEnnemi_, sonImpact_, sonMur_, sonMine_,
      sonPosee_, sonCoeur_, sonVide_, sonDepannage_, sonCaisse_, sonLave_, sonVapeur_, sonArbre_, sonPerdu_;
  float volumeLave_ = 0;

  // Mesures (remises à zéro toutes les 2 s)
  uint32_t debutMesure_ = 0, nbUrgences_ = 0;
  uint32_t usLogiqueMax_ = 0, usLaveMax_ = 0, usTuilesMax_ = 0;
};
