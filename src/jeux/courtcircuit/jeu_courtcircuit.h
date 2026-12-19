#pragma once
// Jeu « COURT-CIRCUIT » (étape 12) : des paires de LED de deux couleurs tombent sur un circuit
// infesté de bugs ; 4 cases de même couleur alignées grillent (règles : lib/courtcircuit/partie.h).
//   1. Choix : 1 ou 2 joueurs, niveau (celui de chaque joueur à 2 : le meilleur peut se donner un
//      handicap), vitesse. ▲ ▼ changent de ligne, ◀ ▶ de valeur, Valider = jouer.
//   2. Partie : ◀ ▶ déplacent (tenues : répétition), ▼ tenue accélère, ▲ ou Valider tournent, dé
//      (levier vers le haut) pose d'un coup ; joystick droit de la télécommande : tourne à gauche
//      ou à droite. À 1 joueur : niveaux à la suite, le score s'ajoute. À 2 joueurs : duel, même
//      tirage de pièces ; les réactions en chaîne envoient des résistances ; 3 manches pour gagner.
//   3. Résultat : Valider = suite, dé = retour au choix.
// Joueur déconnecté : partie en pause jusqu'à son retour (dé d'un autre joueur = retour au choix).
// Effets calculés au lancement (synthese.h), musiques petit à petit ensuite (musique.h) : rien à
// mettre sur la carte SD. Un morceau tiré au sort, en boucle, puis celui de la fin de partie.
#include "dessin.h"
#include "jeu.h"
#include "musique.h"
#include "partie.h"
#include "synthese.h"
#include "toile.h"

class JeuCourtCircuit : public noyau::Jeu {
 public:
  JeuCourtCircuit() : toile_(noyau::Ecran::LARGEUR, noyau::Ecran::HAUTEUR) {}

  void init(noyau::Contexte& contexte) override;
  void evenement(const noyau::Evenement& evenement) override;
  void actualiser(uint32_t dtMs) override;
  void dessiner() override;
  void fin() override;
  bool pleinEcran() const override { return true; }

 private:
  enum class Phase : uint8_t { Choix, Depart, Partie, Resultat };

  void allerAuChoix();
  void choisirJoueurs();
  void commencerManche();
  void terminerManche();
  void commander(int k);          // flèches tenues et joystick droit du joueur k
  void jouerEvenements(int k);
  void son(courtcircuit::Effet effet, uint8_t voix, float volume);
  void musique(bool active);
  void jouerMorceau();             // celui du déroulement, s'il est calculé
  void suivreMusique(float dt);    // passage au morceau de la fin
  void preparerMusiques();         // un peu à chaque image
  bool prete(courtcircuit::Morceau morceau) const { return musiques_[(int)morceau].donnees; }
  int indiceJoueur(uint8_t joueur) const;  // 0 ou 1, -1 : pas dans la partie
  bool absent() const;

  void peindreFond();
  void dessinerChoix();
  void dessinerSolo();
  void dessinerDuel();
  void message(const char* titre, uint16_t couleur, const char* ligne1, const char* ligne2);
  void cadre(int16_t y, int16_t hauteur);
  void texte(int16_t x, int16_t y, const char* texte, uint16_t couleur);
  void texteCentre(int16_t y, const char* texte, uint16_t couleur);

  noyau::Contexte* c_ = nullptr;
  noyau::Toile toile_;
  uint16_t* image_ = nullptr;
  uint16_t* fond_ = nullptr;  // circuit et cadres, recopié à chaque image
  noyau::Son sons_[(int)courtcircuit::Effet::NB];
  noyau::Son musiques_[(int)courtcircuit::Morceau::NB];  // donnees vides : pas encore jouable
  int16_t* tampons_[(int)courtcircuit::Morceau::NB] = {};
  courtcircuit::Morceau ordre_[(int)courtcircuit::Morceau::NB] = {};  // ordre de calcul
  int calculees_ = 0;
  uint32_t debutCalcul_ = 0, tempsCalcul_ = 0;  // ms, µs
  courtcircuit::PreparationMusique preparation_;
  courtcircuit::Deroulement deroulement_;

  Phase phase_ = Phase::Choix;
  int nb_ = 1;                 // joueurs de la partie
  uint8_t joueurs_[2] = {};    // leurs numéros (0 : pas encore là)
  int ligne_ = 0;              // choix : 0 joueurs, 1 niveau, 2 vitesse
  int niveaux_[2] = {1, 1};
  int vitesse_ = 0;
  courtcircuit::Partie parties_[2];
  int manches_[2] = {};
  int gagnant_ = -1;           // de la manche (-1 : égalité, ou perdu à 1 joueur)
  uint32_t score_ = 0;         // niveaux déjà finis (1 joueur)
  float temps_ = 0, attente_ = 0;
  bool descente_[2] = {};     // joystick gauche poussé vers le bas
  int8_t joystick_[2] = {};    // joystick droit déjà poussé : -1, 0, 1
  bool musique_ = false, pause_ = false;
  bool morceauJoue_ = false;   // la musique est demandée et son morceau est lancé
};
