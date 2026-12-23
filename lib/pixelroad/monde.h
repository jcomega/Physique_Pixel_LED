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
// Un objet Monde garde de petits caches (routes, champs de bruit) : utiliser un Monde par tâche (cœur).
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

// Forme d'une route courbe à une fraction u : décalage du milieu et sqrt(1 + pente²)
struct Coupe {
  float decalage = 0, facteur = 1;
};

struct Depart {
  float x, y, angle;  // angle : 0 = vers le haut, pi/2 = vers la droite
};

class Monde {
 public:
  // allege (Arène Combat) : moitié moins de décor et lacs plus petits ; Pixel Road : false
  // grandes (AVENTURE) : grandes régions d'un seul tenant (COTE_REGION px) au lieu de petites taches mêlées,
  // et ponts plus larges (18 px au moins au lieu de 14)
  void initialiser(uint32_t graine, bool allege = false, bool grandes = false);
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
  friend class ZoneSol;
  // Champs de bruit lents à calculer (régions, rivières, lacs, champs cultivés, terre) :
  // calculés aux nœuds d'une maille de MAILLE px (gardés en cache) puis interpolés
  static constexpr int MAILLE = 8;
  struct Champs {
    float urbain, temperature, humidite, riviere, lac, champ, terreForet, terreDesert;
    // Grandes régions : urbain et temperature portent le point déformé (x, y), region celle des nœuds (-1 : à calculer)
    int8_t region;
  };
  struct EntreeChamps {
    int32_t gx, gy;
    bool valide = false;
    Champs c;
  };
  static constexpr int TAILLE_CACHE_CHAMPS = 512;
  Champs champsCalcules(int32_t gx, int32_t gy) const;
  const Champs& champsMaille(int32_t gx, int32_t gy) const;
  Champs champs(float x, float y) const;
  // Interpolation entre les 4 nœuds n (haut gauche, haut droit, bas gauche, bas droit)
  static Champs interpoler(const Champs* n, float tx, float ty);
  Region regionDe(const Champs& c) const;
  Region grandeRegion(float x, float y) const;

  // Routes sous un point : la plus importante, et la distance au bord le plus proche
  struct Examen {
    bool surRoute = false;
    TypeRoute type = TypeRoute::CHEMIN;
    float bordMin = 1e9f;
    float bordPont = 1e9f;  // comme bordMin, routes élargies à largeurPont_ (ponts sur l'eau)
  };
  // Fin du calcul du sol (eau, sol de la région), commune à sol() et ZoneSol
  static Sol solFinal(const Champs& ch, Region reg, const Examen& ex);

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
  bool allege_ = false, grandes_ = false;
  float largeurPont_ = 14;  // px : un pont sur l'eau, au moins
  mutable EntreeCache cache_[TAILLE_CACHE];
  mutable EntreeChamps cacheChamps_[TAILLE_CACHE_CHAMPS];
};

// Sol d'une zone rectangulaire (une tuile, marge comprise), ligne par ligne : exactement le
// résultat de sol() aux points (x0 + k, y0 + l), mais bien plus vite (routes proches, ronds-points
// et courbes calculés une fois pour la zone, nœuds de la maille repris d'un pixel à l'autre).
// Le monde doit rester le même entre preparer() et lignes().
class ZoneSol {
 public:
  static constexpr int LARGEUR_MAX = CASE + 2;
  static constexpr int MAX_ROUTES = 32;

  void preparer(const Monde& monde, float x0, float y0, int largeur, int hauteur);
  bool prete(const Monde& monde, float x0, float y0) const {
    return monde_ == &monde && x0_ == x0 && y0_ == y0 && graine_ == monde.graine();
  }
  // Lignes [debut, fin[ : sortie reçoit (fin - debut) x largeur valeurs de Sol
  void lignes(int debut, int fin, uint8_t* sortie) const;

 private:
  const Monde* monde_ = nullptr;
  uint32_t graine_ = 0;
  float x0_ = 0, y0_ = 0;
  int largeur_ = 0, hauteur_ = 0;
  Route routes_[MAX_ROUTES];
  int nbRoutes_ = 0;
  Coupe colonnes_[MAX_ROUTES][LARGEUR_MAX];  // routes horizontales : coupe à chaque colonne
  int32_t ni0_ = 0, nj0_ = 0;                // ronds-points des nœuds de la zone
  bool rond_[4][4] = {};
};

}  // namespace pixelroad
