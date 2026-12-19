#pragma once
// Court-Circuit : règles de la grille d'un joueur (C++ pur, sans allocation, testé en native).
// Des paires de LED de deux couleurs tombent sur un circuit infesté de bugs. ALIGNEMENT (4) cases
// de même couleur ou plus, en ligne ou en colonne (LED et bugs mélangés), grillent ensemble ; ce
// qui n'est plus soutenu tombe et peut griller à son tour (réaction en chaîne). Les bugs ne
// tombent jamais. Plus aucun bug : gagné. Plus de place pour la pièce suivante : perdu.
// Condensateur : chaque case grillée le charge ; plein (CHARGE_MAX), la pièce suivante devient un
// éclair, qui grille tout ce qui l'entoure là où il se pose.
// Duel : au moins 2 alignements grillés avec une même pièce envoient autant de résistances (4 au
// plus) à l'adversaire. Une résistance n'a pas de couleur : elle grille avec une case voisine.
// Même graine et même niveau = mêmes bugs et mêmes pièces.
#include <cstdint>

namespace courtcircuit {

constexpr int COLONNES = 9, RANGEES = 17;
constexpr int ALIGNEMENT = 4;
constexpr int NB_COULEURS = 3;        // avec 4, le robot d'essai perd toutes ses parties
constexpr int NIVEAU_MAX = 20;
constexpr int NB_VITESSES = 3;        // 0 lente, 1 moyenne, 2 vive
constexpr int CHARGE_MAX = 24;        // cases grillées pour un éclair
constexpr int ATTAQUE_MAX = 4;        // résistances envoyées, ou reçues à la fois
constexpr int PIECES_PAR_PALIER = 10; // la chute accélère toutes les 10 pièces
constexpr float CHUTE_RAPIDE_S = 0.04f;     // par rangée, flèche bas tenue
constexpr float DELAI_POSE_S = 0.3f;        // encore déplaçable pendant ce temps une fois en bas
constexpr float DELAI_REPETITION_S = 0.22f, PERIODE_REPETITION_S = 0.07f;  // gauche / droite tenues
constexpr float DUREE_GRILLADE_S = 0.4f;    // les cases grillent avant de disparaître
constexpr float PERIODE_TOMBE_S = 0.07f;    // par rangée, pour ce qui n'est plus soutenu

enum class Type : uint8_t { VIDE, BUG, LED, RESISTANCE };
// Position de l'autre moitié de la paire
enum class Lien : uint8_t { SEUL, HAUT, DROITE, BAS, GAUCHE };

struct Cellule {
  Type type = Type::VIDE;
  uint8_t couleur = 0;  // 0 à NB_COULEURS - 1 (BUG et LED)
  Lien lien = Lien::SEUL;
};

// Paire qui tombe. Elle tourne dans un carré de 2 x 2 dont (colonne, rangee) est le coin bas gauche
struct Piece {
  int colonne = 0, rangee = 0;
  uint8_t orientation = 0;  // quarts de tour à droite ; pair : couchée, impair : debout
  uint8_t couleurs[2] = {0, 0};
  bool eclair = false;
  // Case de la moitié k (0 ou 1), et côté où se trouve l'autre
  void moitie(int k, int& c, int& r) const;
  Lien lien(int k) const;
};

enum class Action : uint8_t { GAUCHE, DROITE, TOURNER, TOURNER_INVERSE, LACHER };
enum class Etat : uint8_t { CHUTE, GRILLADE, TOMBE, GAGNE, PERDU };

// Ce qui s'est passé depuis le dernier prendreEvenements() (sons)
enum : uint16_t {
  EVT_DEPLACE = 1, EVT_TOURNE = 2, EVT_POSE = 4, EVT_GRILLE = 8, EVT_CHAINE = 16, EVT_ECLAIR = 32,
  EVT_RESISTANCES = 64, EVT_CHARGE = 128, EVT_GAGNE = 256, EVT_PERDU = 512
};

class Partie {
 public:
  void commencer(uint32_t graine, int niveau, int vitesse);  // niveau 1 à NIVEAU_MAX, vitesse 0 à 2
  // Appui (ignoré si aucune pièce ne tombe) ; true si la pièce a bougé
  bool action(Action a);
  // Flèches gardées enfoncées : répétition à gauche et à droite. bas : 0 = relâchée, 1 = flèche
  // tenue (chute rapide, pose immédiate), entre les deux = joystick : fraction de la vitesse de
  // chute rapide, et la pièce posée reste déplaçable comme d'habitude
  void maintenir(bool gauche, bool droite, float bas);
  void actualiser(float dt);

  int prendreAttaque();      // résistances à envoyer à l'adversaire (remis à zéro)
  void recevoir(int nombre); // elles tombent avant la pièce suivante

  Etat etat() const { return etat_; }
  bool finie() const { return etat_ == Etat::GAGNE || etat_ == Etat::PERDU; }
  const Cellule& cellule(int c, int r) const { return grille_[r][c]; }
  bool grillee(int c, int r) const { return marquees_[r][c]; }  // en train de griller
  float progressionGrillade() const { return etat_ == Etat::GRILLADE ? temps_ / DUREE_GRILLADE_S : 0; }
  const Piece& piece() const { return piece_; }
  const Piece& suivante() const { return suivante_; }
  int rangeePose() const;    // rangée où la pièce se poserait (repère au sol)
  int bugs() const { return bugs_; }
  int bugs(int couleur) const;
  // Presque gagné (un tiers des bugs du départ ou moins) ou presque perdu (LED posées dans les rangées de
  // danger, en haut, sauf celles qui grillent) : la musique change
  bool finProche() const;
  int charge() const { return charge_; }
  uint32_t score() const { return score_; }
  int niveau() const { return niveau_; }
  int chaine() const { return chaine_; }  // étapes de la réaction en cours
  int enAttente() const { return attente_; }
  uint32_t pieces() const { return pieces_; }
  float periode() const;     // secondes par rangée en ce moment
  uint16_t prendreEvenements();

  static int nombreBugs(int niveau);
  static int hauteurBugs(int niveau);     // rangées du bas où sont les bugs : 9 à 12
  static int bugsFin(int niveau) { return nombreBugs(niveau) / 3; }  // 2 à 21
  static int rangeesDanger(int niveau);   // la moitié de la place libre au-dessus des bugs : 4 à 2
  // La pièce tient-elle là ? (au-dessus de la grille : oui)
  bool tient(const Piece& p) const;
  // Tests : remplace le contenu (nullptr : vide), sans toucher à la pièce
  void poserCellule(int c, int r, const Cellule& cellule);
  void fixerPiece(const Piece& p) { piece_ = p; }

 private:
  uint32_t tirer(uint32_t& etat);
  void placerBugs();
  Piece nouvellePiece();
  void entrerPiece();
  void poser();
  void apresMouvement();
  bool chercherAlignements();
  void detruire();
  bool tomberUneRangee();
  void finDeTour();
  bool deplacer(int dc);
  bool tourner(int sens);

  Cellule grille_[RANGEES][COLONNES];
  bool marquees_[RANGEES][COLONNES] = {};
  Piece piece_, suivante_;
  Etat etat_ = Etat::PERDU;
  uint32_t hasardBugs_ = 1, hasardPieces_ = 1, hasardChute_ = 1;
  int niveau_ = 1, vitesse_ = 0;
  int bugs_ = 0, charge_ = 0, chaine_ = 0, alignements_ = 0, attaque_ = 0, attente_ = 0;
  uint32_t score_ = 0, pieces_ = 0;
  float temps_ = 0, contact_ = 0, repetition_ = 0;
  bool gauche_ = false, droite_ = false, basBloque_ = false;
  float bas_ = 0;
  uint16_t evenements_ = 0;
};

}  // namespace courtcircuit
