#pragma once
// Arène Combat : suite des arènes (C++ pur, sans allocation, testé en native).
// Une arène = l'écran (128 x 128 px) = 2 x 2 cases d'un monde de Pixel Road (sol, eau, décor),
// entourée d'un mur avec une ouverture d'entrée et une de sortie. L'arène suivante est collée à
// la sortie (son entrée est la même ouverture) : on traverse une suite de salles du même monde.
// Sens unique : on ne revient jamais vers une arène déjà traversée (jamais vers la gauche, et pas
// de demi-tour vertical sans être passé à droite entre deux). L'entrée est fermée par une
// barrière (les voitures arrivent déjà dans l'arène).
// Chaque arène a une grille d'obstacles de COTE_GRILLE x COTE_GRILLE cellules de PAS_GRILLE px
// (eau, objets bloquants, mur) et toujours un passage de l'entrée à la sortie assez large pour une
// voiture : sinon une piste de terre (pont sur l'eau) est tracée de l'entrée à la sortie par le
// centre, et ce qu'elle recouvre n'est plus un obstacle. Même graine = mêmes arènes.
// Préparation en petits morceaux (PreparationArene) : sur l'ESP32, une arène d'un coup prend
// ~100 ms ; le jeu prépare la suivante pendant la partie.
#include <cstdint>

#include "monde.h"
#include "tuiles.h"

namespace arenecombat {

using pixelroad::CASE;
using pixelroad::Monde;

constexpr int COTE_ARENE = 128;                    // px (l'écran)
constexpr int CASES_ARENE = COTE_ARENE / CASE;     // 2 cases de côté
constexpr int PAS_GRILLE = 2;                      // px par cellule
constexpr int COTE_GRILLE = COTE_ARENE / PAS_GRILLE;
constexpr int EPAISSEUR_MUR = 4;                   // px (2 cellules)
constexpr int LARGEUR_OUVERTURE = 20;              // px
constexpr int LARGEUR_PISTE = 14;                  // px
constexpr int DEGAGEMENT = 2;                      // cellules libres autour du passage (voiture de 10 x 5)
constexpr float PROFONDEUR_SORTIE = 16;            // px : au-delà de la sortie, la voiture peut avancer
constexpr int PLACES_BONUS_MIN = 4, MAX_PLACES_BONUS = 12;  // places où un bonus peut apparaître
constexpr float AVANCE_FUYARD = 30;                // px : le fuyard réapparaît à ~30 px de l'entrée...
constexpr float ECART_POURSUIVANT = 16;            // ... le poursuivant 16 px derrière lui

enum Bord : uint8_t { HAUT, DROITE, BAS, GAUCHE };

struct Ouverture {
  Bord bord = GAUCHE;
  int centre = COTE_ARENE / 2;  // px le long du bord (depuis la gauche ou le haut)
};

struct Place {
  float x = 0, y = 0, angle = 0;  // px du monde ; angle : 0 = vers le haut
};

// Contenu d'une cellule de la grille
// ECRASABLE : arbre ou cactus debout ; un tank y roule (et l'écrase), un obus s'y arrête
enum Cellule : uint8_t { LIBRE = 0, EAU = 1, OBJET = 2, MUR = 3, PISTE = 4, BARRIERE = 5, ECRASABLE = 6 };

struct Chose {  // un objet du décor de l'arène
  float x = 0, y = 0, demiL = 0, demiH = 0;  // px du monde
  pixelroad::TypeObjet type = pixelroad::TypeObjet::ARBRE;
  bool rond = true, bloquant = true, ecrasee = false;
};
constexpr int MAX_CHOSES = 128;
// Ce que les tanks écrasent : arbres, sapins, cactus et buissons (les buissons ne gênent jamais)
bool ecrasable(pixelroad::TypeObjet t);

struct Arene {
  int numero = 0;
  int32_t ci = 0, cj = 0;  // case du coin haut gauche dans le monde
  Ouverture entree, sortie;
  bool piste = false;      // une piste ou une clairière a été tracée
  Place departs[2];        // début de manche : côte à côte devant l'entrée
  Place arrivees[2];       // changement d'arène : [0] fuyard devant, [1] poursuivant derrière
  int nbBonus = 0;         // places des bonus : atteintes depuis l'entrée, espacées, pas sous le score
  Place bonus[MAX_PLACES_BONUS];
  uint8_t grille[COTE_GRILLE * COTE_GRILLE];  // Cellule
  int nbChoses = 0;
  Chose choses[MAX_CHOSES];
  // L'objet écrasable encore debout que touche un tank en (x, y, angle) ; -1 : aucun
  int sousLeTank(float x, float y, float angle) const;
  // L'écrase : ses cellules se libèrent (les obus passent)
  void ecraser(int k, const Monde& monde);
  uint8_t acces[COTE_GRILLE * COTE_GRILLE / 8];  // bit = cellule atteinte depuis l'entrée par une voiture

  float x0() const { return ci * (float)CASE; }  // coin haut gauche (px du monde)
  float y0() const { return cj * (float)CASE; }
  // Cellule sous le point (x, y) du monde (MUR hors de l'arène)
  Cellule cellule(float x, float y) const;
  // Une voiture peut-elle être en (x, y) ? Dans l'arène : sol libre ou piste ; dehors : seulement
  // juste derrière la sortie (PROFONDEUR_SORTIE px), pour la franchir
  bool libre(float x, float y) const;
  // Une voiture au point (x, y) peut-elle rejoindre l'entrée et la sortie ?
  bool accessible(float x, float y) const;
  // Le point (x, y) est-il passé de l'autre côté de la sortie ?
  bool sorti(float x, float y) const;
  // Le point (x, y) est-il sur la piste (on y roule comme sur la terre) ?
  bool surPiste(float x, float y) const { return cellule(x, y) == PISTE; }
};

// Préparation de l'arène suivante en petits morceaux (une rangée de sol, une case de décor ou une
// sortie essayée par appel). L'arène a est écrite au fur et à mesure : ne pas s'en servir avant
// la fin. Le monde doit rester valable pendant la préparation
class PreparationArene {
 public:
  // precedente = nullptr : première arène (entrée à gauche) ; precedente peut changer ensuite
  void commencer(const Monde& monde, uint32_t graine, const Arene* precedente, Arene& a);
  // Un morceau ; true quand l'arène est prête (ensuite, ne fait plus rien)
  bool avancer();
  bool prete() const { return etape_ == Etape::FINI; }
  void finir() {
    while (!avancer()) {
    }
  }

 private:
  enum class Etape : uint8_t { SOL, OBJETS, SORTIES, PLACES, FINI };
  const Monde* monde_ = nullptr;
  uint32_t graine_ = 0;
  Arene* a_ = nullptr;
  Etape etape_ = Etape::FINI;
  int rang_ = 0;  // rangée de sol, case de décor ou sortie essayée
  Ouverture candidats_[9];
  int nbCandidats_ = 0;
  uint8_t sol_[COTE_GRILLE * COTE_GRILLE];  // eau et objets, sans les murs
};

// Arène suivante d'un coup (tests, aperçus)
void preparerArene(const Monde& monde, uint32_t graine, const Arene* precedente, Arene& a);

// Un passage (assez large pour une voiture) existe-t-il de l'entrée à la sortie ? (tests)
bool passage(const Arene& a);

// Peint le mur, la barrière de l'entrée et la piste (terre, ou planches sur l'eau) par-dessus la
// tuile déjà peinte de la case (i, j) de l'arène (pixels : CASE x CASE, RGB565, comme Tuiles)
void peindreArene(const Arene& a, int32_t i, int32_t j, uint16_t* pixels);

// Trace de pneu dans le fond peint de l'arène (COTE_ARENE x COTE_ARENE) au point (x, y) du monde :
// seulement le sol nu (ni mur, ni décor, ni eau, ni pont)
void marquerTrace(const Arene& a, const Monde& monde, uint16_t* fond, float x, float y, pixelroad::GenreTrace genre);

// Chevrons jaunes devant la sortie, pointés vers elle, dans une image (largeur x hauteur) dont le
// coin haut gauche est au point (ox, oy) du monde ; phase : décalage de l'animation (0, 1, 2…)
void dessinerSortie(const Arene& a, uint16_t* image, int largeur, int hauteur, int32_t ox, int32_t oy, int phase);

}  // namespace arenecombat
