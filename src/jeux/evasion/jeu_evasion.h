#pragma once
// Jeu « Evasion » (étape 9) : faire sortir sa bille du terrain malgré un ennemi qui réagit
// au bruit de la pièce (micros). Même déroulement que le Labyrinthe :
//   1. Avant chaque partie : seuil de bruit (vu-mètre en direct) et quantité de murs
//      (peu, moyen, beaucoup) ; ▲ ▼ choisir la ligne, ◀ ▶ changer, puis Valider.
//   2. Terrain : quelques murs, sortie au hasard sur un bord ; l'ennemi apparaît à côté.
//   3. Chaque joueur connecté (J1 -> J4) à son tour : Valider sur SON téléphone lance le
//      chrono, il penche la table pour amener sa bille à la sortie (2 min au plus).
//      Sous le seuil l'ennemi ne bouge plus ; au-dessus il rejoint la bille en contournant
//      les murs, d'autant plus vite que le bruit est fort. Bouton dé (n'importe quel joueur,
//      avant le départ ou pendant la course) : un ennemi de plus, 4 au plus ; 1 seul à chaque tour. Bille attrapée = partie perdue pour ce joueur.
//   4. Classement ; Valider = nouvelle manche (nouveau terrain), dé = rechoisir les réglages.
// Sons pendant la course (un seul son à la fois, micros muets pendant un son) : un coup de
// cœur (0,35 s) toutes les 1,5 s, 0,9 s ou 0,5 s selon la vitesse de l'ennemi (rien s'il est
// immobile), les micros écoutant entre deux coups ; ronflement (1 s, puis 1 s d'écoute) à la
// place s'il est à moins de 30 px de la bille. Sortie = applaudissements, attrapé = « hungry ».
// Sans téléphone : un seul tour, lancé par BOOT ou n'importe quel Valider.
#include "evasion.h"
#include "jeu.h"

class JeuEvasion : public noyau::Jeu {
 public:
  void init(noyau::Contexte& contexte) override;
  void evenement(const noyau::Evenement& evenement) override;
  void actualiser(uint32_t dtMs) override;
  void dessiner() override;
  void fin() override;

 private:
  enum class Etat : uint8_t { ChoixSeuil, Attente, Course, Arrivee, Classement };
  static constexpr uint32_t ABANDON = 0xFFFFFFFF;
  static constexpr uint32_t ATTRAPE = 0xFFFFFFFE;

  void annoncerChoix();
  void nouvelleManche();
  void commencerTour();
  void terminerTour(uint32_t temps);
  void annoncerClassement();
  void trierClassement(int ordre[]) const;
  void mesurerBruit();
  void sonDeCourse(uint32_t maintenant);
  uint8_t joueurDuTour() const { return participants_[tour_]; }
  uint16_t couleurJoueur(uint8_t joueur) const;
  void dessinerTerrain();
  void dessinerEnnemi(const evasion::Ennemi& ennemi);
  void ajouterEnnemi(uint8_t joueur);
  void cadreTexte(int16_t y, uint16_t couleur, const char* texte);
  static void formaterTemps(uint32_t ms, char* sortie, size_t taille);

  noyau::Contexte* c_ = nullptr;
  Etat etat_ = Etat::ChoixSeuil;
  int seuilDb_ = -50;
  evasion::Densite densite_ = evasion::MOYEN;
  int ligneChoix_ = 0;  // 0 = seuil de bruit, 1 = murs
  float bruitDb_ = -96.0f;  // niveau lissé des micros (le plus fort des deux)
  float vitesseEnnemi_ = 0;
  evasion::Terrain terrain_;
  evasion::Bille bille_;
  evasion::Ennemi ennemis_[evasion::MAX_ENNEMIS];
  int nbEnnemis_ = 1;

  uint8_t participants_[noyau::Reseau::MAX_JOUEURS] = {};  // numéros des joueurs (0 = sans téléphone)
  uint32_t temps_[noyau::Reseau::MAX_JOUEURS] = {};        // ms, ATTRAPE ou ABANDON si pas sorti
  int nbParticipants_ = 0, tour_ = 0;
  uint32_t debutCourse_ = 0, finArrivee_ = 0, secondesAnnoncees_ = 0;

  noyau::Son sonVictoire_, sonArrivee_, sonFleche_, sonEnnemi_, sonAttrape_, sonRonfle_, sonsCoeur_[3];
  uint32_t prochainSon_ = 0;  // début du prochain cycle son + écoute (millis)
  uint16_t murs_ = 0, sortie_ = 0, blanc_ = 0, gris_ = 0, jaune_ = 0, vert_ = 0, rouge_ = 0;
};
