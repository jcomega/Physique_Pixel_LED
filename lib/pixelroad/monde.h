#pragma once
// Pixel Road : le monde procédural infini (C++ pur, sans allocation, testé en native).
// Coordonnées en pixels du monde (x vers la droite, y vers le bas), départ près de (0, 0).
//
// Régions : trois champs de bruit à grande échelle (température, humidité, urbanisation, ~500 px)
// décident de la région en chaque point ; frontières légèrement déformées pour les mélanger.
// Routes : grille de cases de CASE px. Sur chaque bord de case (nœud (i, j) -> (i+1, j) ou
// (i, j+1)) il peut y avoir une route, courbée entre ses deux nœuds (décalage nul aux nœuds :
// les routes se raccordent toujours). Grandes routes sur des lignes et colonnes entières (la
// ligne j = 0 en est une : départ), routes et chemins ailleurs, plus ou moins nombreux selon la
// région (grille droite et serrée en ville). Ronds-points à certains carrefours. Ponts : une
// route qui passe sur l'eau devient un pont.
// Eau : rivières (lignes d'un bruit, elles serpentent sans fin) et lacs (creux d'un autre bruit),
// gelées en région neige (glace), absentes du désert (lits à sec).
// Décor : liste d'objets par case (arbres, sapins, cactus, maisons…), jamais sur une route ni
// dans l'eau, toujours entièrement dans sa case. Pièces : au plus une par bord de case.
//
// Un objet Monde garde un petit cache de routes : utiliser un Monde par tâche (cœur).
#include <cstdint>

namespace pixelroad {

constexpr int CASE = 64;                // côté d'une case de la grille des routes (px)
constexpr int MAX_OBJETS = 12;          // objets de décor par case
constexpr float RAYON_ROND_POINT = 12;  // anneau de route autour du carrefour
constexpr float RAYON_ILOT = 5;         // îlot central (herbe)

enum class Region : uint8_t { CAMPAGNE, FORET, VILLE, LACS, DESERT, NEIGE, NB };

// Nature du sol en un point : sert à la conduite et au dessin
enum class Sol : uint8_t {
  GRANDE_ROUTE, ROUTE, CHEMIN, PONT,     // routes
  BETON,                                  // trottoirs et quais (ville)
  HERBE, CHAMP, TERRE, SABLE, NEIGE, GLACE,
  EAU,                                    // infranchissable
  NB
};
inline bool estRoute(Sol s) { return s <= Sol::PONT; }

enum Axe : uint8_t { HORIZONTALE, VERTICALE };
enum class TypeRoute : uint8_t { GRANDE, ROUTE, CHEMIN };
enum class Forme : uint8_t { DROITE, DOUCE, EN_S, SERREE };

// Route sur un bord de case, du nœud (i, j) au nœud (i+1, j) (horizontale) ou (i, j+1)
struct Route {
  int32_t i = 0, j = 0;
  Axe axe = HORIZONTALE;
  TypeRoute type = TypeRoute::ROUTE;
  Forme forme = Forme::DROITE;
  float courbure = 0;  // décalage maximal du milieu (px, signé)
  float largeur = 11;  // px
};

enum class TypeObjet : uint8_t { ARBRE, SAPIN, CACTUS, ROCHER, BUISSON, MEULE, MAISON, FERME, IMMEUBLE, NB };

struct Objet {
  TypeObjet type = TypeObjet::ARBRE;
  uint8_t variante = 0;  // 0 à 3 : couleurs, forme
  uint8_t hauteur = 0;   // relief (px) : décalage du toit / de la cime au dessin
  bool rond = true;      // collision : disque de rayon demiL, sinon rectangle demiL x demiH
  bool bloquant = true;  // false : on passe à travers (buissons)
  float x = 0, y = 0;    // centre (px du monde)
  float demiL = 3, demiH = 3;
};

enum class TypePiece : uint8_t { NORMALE, TRIPLE, CHRONO };

struct Piece {
  uint32_t cle = 0;  // identifiant unique (bord de case)
  TypePiece type = TypePiece::NORMALE;
  float x = 0, y = 0;
};

struct Depart {
  float x, y, angle;  // angle : 0 = vers le haut, pi/2 = vers la droite
};

class Monde {
 public:
  void initialiser(uint32_t graine);
  uint32_t graine() const { return graine_; }

  Region region(float x, float y) const;
  Sol sol(float x, float y) const;

  // Route sur le bord (i, j, axe) : false s'il n'y en a pas
  bool route(int32_t i, int32_t j, Axe axe, Route& r) const;
  // Point de la route à la fraction u (0 = nœud de départ, 1 = nœud d'arrivée)
  static void point(const Route& r, float u, float& x, float& y);
  // Carrefour (i, j) aménagé en rond-point ?
  bool rondPoint(int32_t i, int32_t j) const;

  // Décor de la case (i, j) (de i*CASE à (i+1)*CASE) : nombre d'objets écrits (MAX_OBJETS au plus)
  int objets(int32_t i, int32_t j, Objet* sortie) const;
  // Pièces des bords partant du nœud (i, j) : 2 au plus
  int pieces(int32_t i, int32_t j, Piece* sortie) const;

  Depart depart() const;

 private:
  struct EntreeCache {
    int32_t i, j;
    uint8_t axe;
    bool valide = false, existe = false;
    Route r;
  };
  static constexpr int TAILLE_CACHE = 128;

  bool routeCalculee(int32_t i, int32_t j, Axe axe, Route& r) const;
  bool placeLibre(float x, float y, float demiL, float demiH) const;

  uint32_t graine_ = 0;
  mutable EntreeCache cache_[TAILLE_CACHE];
};

}  // namespace pixelroad
