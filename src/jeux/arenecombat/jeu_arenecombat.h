#pragma once
// Jeu « ARENE COMBAT » (étape 11) : 2 joueurs en voiture dans une suite d'arènes tirées du monde
// de Pixel Road (lib/arenecombat).
//   1. Attente : la première arène en fond, J1 et J2 (les 2 premiers joueurs connectés) à leur
//      couleur ; Valider (ou BOOT) = jouer, quand ils sont deux.
//   2. Jeu : chaque joueur conduit sa voiture, comme dans Pixel Road : télécommande (joystick
//      gauche vertical = gaz, droit horizontal = volant, sans turbo) ou flèches gardées enfoncées
//      du téléphone. Les voitures rebondissent l'une sur l'autre. La sortie est marquée par des
//      chevrons jaunes, l'entrée fermée par une barrière. Le premier qui sort disparaît ; quand
//      l'autre le suit (ou DELAI_POURSUITE_S plus tard), l'image glisse vers l'arène suivante,
//      collée à la sortie : le fuyard réapparaît devant l'entrée, le poursuivant derrière.
//   3. Manches (match.h) : 3 points de vie ; un obus ou une mine (armes.h) en enlève un, et la voiture
//      clignote, intouchable, pendant 4 s. Levier vers le haut = canon, vers le bas = mine (une fois
//      par poussée) ; au téléphone : Valider = canon, dé = mine. À 0 : manche perdue ; score pendant 3 s, puis arène
//      suivante, décompte (un bip par chiffre, un long au départ), vie pleine. Le premier à 3 manches gagne : score pendant 6 s, puis retour
//      au menu (Valider : tout de suite).
//      Bonus (bonus.h), 2 par arène : munitions, réparation, bouclier (bulle bleue,
//      arrête un coup, 10 s). Voiture bloquée : bouton de la télécommande = remise sur la route.
//      Voiture détruite : grosse explosion pendant DUREE_DESTRUCTION_S, puis le score.
//   Un joueur déconnecté : retour à l'attente, nouveau monde.
// Chaque arène est peinte une fois dans un fond (tuiles du monde + mur + piste), puis chaque image
// = fond avec l'eau animée + chevrons + voitures, envoyée d'un coup (pleinEcran()). L'arène
// suivante (grille, tuiles, fond) est préparée en petits morceaux pendant la partie.
// Mesures sur le port série toutes les 2 s.
#include "arenes.h"
#include "telecommande.h"
#include "armes.h"
#include "bonus.h"
#include "duel.h"
#include "effets.h"
#include "jeu.h"
#include "match.h"
#include "synthese.h"
#include "toile.h"
#include "tuiles.h"

class JeuAreneCombat : public noyau::Jeu {
 public:
  JeuAreneCombat() : toile_(noyau::Ecran::LARGEUR, noyau::Ecran::HAUTEUR) {}

  void init(noyau::Contexte& contexte) override;
  void evenement(const noyau::Evenement& evenement) override;
  void actualiser(uint32_t dtMs) override;
  void dessiner() override;
  void fin() override;
  bool pleinEcran() const override { return true; }

 private:
  enum class Phase : uint8_t { Attente, Decompte, Jeu, Glissement, FinManche };
  // Préparation de l'arène suivante : grille, puis ses 4 tuiles, puis son fond
  enum class Suivante : uint8_t { Aucune, Arene, Tuiles, Fond, Prete };

  // Déroulement
  void nouvellePartie();
  void choisirJoueurs();
  void commencerSuivante();
  void preparerSuivante(uint32_t budgetUs);
  void finirSuivante();
  void changerArene();
  void glisserVersSuivante();      // la place de l'arène suivante devient la courante
  void lancerDecompte();
  void creerSon(courtcircuit::Effet effet, noyau::Son& son);
  void finirManche();
  void passerManche();
  pixelroad::Commande lireCommande(uint8_t joueur) const;
  void lireLevier(int k);
  void ramasser();                   // bonus pris : effet, son
  void depanner(int k);              // remise sur la route
  void utiliser(int k, bool canon);  // tire ou pose une mine, avec le son
  void fenetreTuiles();
  void composerTuile(int place, int k, bool exiger);

  // Dessin
  void copierFond(int place, int32_t ox, int32_t oy, const uint16_t eau[4]);
  void dessinerAttente();
  void dessinerJeu();
  void dessinerFinManche();
  void cadre(int16_t y, int16_t hauteur);
  void texteCentre(int16_t y, const char* texte, uint16_t couleur);
  void laisserTraces(const pixelroad::Commande commandes[2], float dt);  // pneus et poussière
  void ecraserDecor();
  void repeindre(float x, float y);  // le fond, autour d'un objet écrasé
  void oublierTraces();  // voitures déplacées : pas de trait depuis l'ancienne place
  void journal();
  void reglerMoteurs(const pixelroad::Commande commandes[2]);

  noyau::Contexte* c_ = nullptr;
  pixelroad::Monde monde_;
  uint32_t graine_ = 0;
  pixelroad::Tuiles tuiles_;
  arenecombat::Arene arenes_[2];        // l'arène courante et la suivante (places 0 et 1)
  uint16_t* fonds_[2] = {};             // leur fond peint (128 x 128), même place
  int courante_ = 0, ancienne_ = 1;     // places de l'arène affichée et de la précédente (glissement)
  arenecombat::PreparationArene preparation_;
  Suivante suivante_ = Suivante::Aucune;
  int tuilesComposees_ = 0;
  uint16_t tampon_[pixelroad::CASE * pixelroad::CASE];  // une tuile + mur et piste
  arenecombat::Duel duel_;
  arenecombat::Match match_;
  arenecombat::Armes armes_;
  arenecombat::Bonus bonus_;
  pixelroad::Traces traces_[2];        // traces de pneus, une par voiture
  pixelroad::Poussiere poussieres_[2];
  noyau::Toile toile_;
  uint16_t* image_ = nullptr;

  noyau::Son sonMoteur_, sonChoc_, sonBarriere_, sonBip_, sonDepart_;
  noyau::Son sonCanon_, sonImpact_, sonMine_, sonPosee_, sonBonus_, sonDepannage_, sonVide_, sonMur_, sonDetruite_, sonArbre_;

  Phase phase_ = Phase::Attente;
  float finDepannage_[2] = {};  // la voiture remise sur la route clignote jusqu'à ce temps_
  float chenilles_[2] = {};      // px parcourus (dessin des chenilles)
  telecommande::Poussees levier_[2];  // une action par poussée du levier
  uint8_t joueurs_[2] = {};  // numéros des 2 joueurs (0 : pas encore là)
  float temps_ = 0;          // secondes depuis le début (animations)
  float attente_ = 0;        // secondes depuis le début du décompte ou de la fin de manche
  int bips_ = 0;             // chiffres du décompte déjà annoncés
  bool mancheSuivante_ = false;  // le glissement mène à une nouvelle manche (décompte)
  float glisse_ = 0;         // 0 à 1 pendant le glissement vers l'arène suivante

  // Mesures (remises à zéro toutes les 2 s)
  uint32_t debutMesure_ = 0, nbImages_ = 0;
  uint32_t usAssemblage_ = 0, usEnvoi_ = 0, usDuel_ = 0, usPreparation_ = 0, usPreparationMax_ = 0;
  uint32_t debutSuivante_ = 0, usSuivante_ = 0, imagesSuivante_ = 0;  // préparation de l'arène suivante
  uint32_t usChangementMax_ = 0;  // fin forcée de la suivante au changement (pas prête à temps)
};
