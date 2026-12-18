#pragma once
// Jeu « Labyrinthe » (étape 8) : course contre la montre, chacun son tour.
//   1. Choix de la taille des cases (8, 9 ou 10 px -> 16, 14 ou 12 cases) : ◀ ▶ puis Valider.
//   2. Labyrinthe aléatoire ; départ au hasard parmi les 4 cases du centre, sortie sur un bord.
//   3. Chaque joueur connecté (J1 -> J4) à son tour : Valider sur SON téléphone lance le
//      chrono, il penche la table pour amener la bille à la sortie (2 min au plus).
//   4. Classement des temps ; Valider = nouvelle manche (nouveau labyrinthe, même taille),
//      dé = rechoisir la taille.
// Sans téléphone : un seul tour, lancé par BOOT ou n'importe quel Valider.
#include "jeu.h"
#include "labyrinthe.h"

class JeuLabyrinthe : public noyau::Jeu {
 public:
  void init(noyau::Contexte& contexte) override;
  void evenement(const noyau::Evenement& evenement) override;
  void actualiser(uint32_t dtMs) override;
  void dessiner() override;
  void fin() override;

 private:
  enum class Etat : uint8_t { ChoixTaille, Attente, Course, Arrivee, Classement };
  static constexpr uint32_t ABANDON = 0xFFFFFFFF;

  void annoncerTaille();
  void nouvelleManche();
  void commencerTour();
  void terminerTour(uint32_t temps);
  void annoncerClassement();
  uint8_t joueurDuTour() const { return participants_[tour_]; }
  uint16_t couleurJoueur(uint8_t joueur) const;
  void dessinerLabyrinthe();
  void cadreTexte(int16_t y, uint16_t couleur, const char* texte);
  static void formaterTemps(uint32_t ms, char* sortie, size_t taille);

  noyau::Contexte* c_ = nullptr;
  Etat etat_ = Etat::ChoixTaille;
  int indiceTaille_ = 1;  // 0 = 8 px, 1 = 9 px, 2 = 10 px
  labyrinthe::Geometrie geometrie_;
  labyrinthe::Labyrinthe lab_;
  labyrinthe::Bille bille_;

  uint8_t participants_[noyau::Reseau::MAX_JOUEURS] = {};  // numéros des joueurs (0 = sans téléphone)
  uint32_t temps_[noyau::Reseau::MAX_JOUEURS] = {};        // ms, ABANDON si pas arrivé
  int nbParticipants_ = 0, tour_ = 0;
  uint32_t debutCourse_ = 0, finArrivee_ = 0, secondesAnnoncees_ = 0;

  uint32_t dernierChoc_ = 0;  // son de la bille contre un mur

  noyau::Son sonVictoire_, sonArrivee_, sonFleche_, sonRoule_, sonMur_, sonTic_;
  uint16_t murs_ = 0, sortie_ = 0, blanc_ = 0, gris_ = 0, jaune_ = 0, noir_ = 0;
};
