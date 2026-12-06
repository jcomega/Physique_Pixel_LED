#pragma once
// Labyrinthe aléatoire + bille qui roule dedans (jeu « Labyrinthe », étape 8 du PLAN).
// C++ pur, sans allocation : testé sur le Mac (pio test -e native).
//
// Grille carrée de n x n cases (n <= 16), murs fins entre les cases. Labyrinthe « parfait »
// (un seul chemin entre deux cases), généré par parcours en profondeur depuis le départ,
// tiré au hasard parmi les 4 cases du centre ; sortie : une ouverture sur le bord.
//
// À l'écran (repère en pixels, 128 x 128) : un mur occupe une ligne ou une colonne de 1 px,
// aux positions bord(0), bord(1)… ; l'intérieur d'une case k va de bord(k) + 1 à bord(k + 1) - 1.
// Les coins de murs (« poteaux », à chaque croisement) sont toujours pleins.
#include <cstdint>

namespace labyrinthe {

constexpr int TAILLE_MAX = 16;      // cases par côté
constexpr int PIXELS_ECRAN = 128;

enum Direction : uint8_t { HAUT = 1, DROITE = 2, BAS = 4, GAUCHE = 8 };

// ---------- Placement à l'écran ----------
struct Geometrie {
  int cases = 0;     // n
  int taille = 0;    // pixels par case (pas entre deux murs)
  int origine = 0;   // position du premier mur (centrage)

  // Taille de case 8, 9 ou 10 px -> 16, 14 ou 12 cases
  static Geometrie pour(int taillePixels);

  // Position (en pixels) du mur numéro k (0 à cases) ; le dernier est ramené à 127 si besoin
  int bord(int k) const {
    const int v = origine + k * taille;
    return v > PIXELS_ECRAN - 1 ? PIXELS_ECRAN - 1 : v;
  }
  // Rayon de la bille dessinée (fillCircle) ; demi-largeur physique = rayon + 0,5
  int rayonBille() const { return (taille - 4) / 2; }  // 8 et 9 px -> 2, 10 px -> 3
  // Centre de la case (en pixels)
  float centre(int k) const { return (bord(k) + 1 + bord(k + 1)) / 2.0f; }
};

// ---------- Le labyrinthe ----------
class Labyrinthe {
 public:
  // Génère un labyrinthe de n x n cases (2 à TAILLE_MAX) ; même graine = même labyrinthe
  bool generer(int n, uint32_t graine);

  // Construction à la main (tests) : toutes les cases fermées, puis ouverture d'un mur
  void fermer(int n);
  void ouvrir(int x, int y, Direction d);  // ouvre aussi le mur de la case voisine
  void placer(int departX, int departY, int sortieX, int sortieY, Direction sortieCote);

  int cases() const { return n_; }
  bool mur(int x, int y, Direction d) const;  // hors de la grille : true
  int departX() const { return departX_; }
  int departY() const { return departY_; }
  int sortieX() const { return sortieX_; }
  int sortieY() const { return sortieY_; }
  Direction sortieCote() const { return sortieCote_; }

 private:
  uint8_t murs_[TAILLE_MAX][TAILLE_MAX] = {};  // bits Direction = mur présent
  int n_ = 0;
  int departX_ = 0, departY_ = 0, sortieX_ = 0, sortieY_ = 0;
  Direction sortieCote_ = HAUT;
};

// ---------- La bille ----------
// Vitesses en pixels par image (20 ms). La bille ne traverse jamais un mur ni un poteau :
// pour passer d'une case à l'autre, elle doit être dans l'axe du couloir (petit coup de
// pouce automatique si elle est décalée d'au plus 1,5 px).
struct Bille {
  float x = 0, y = 0;    // centre, en pixels
  float vx = 0, vy = 0;
  bool sortie = false;   // a franchi l'ouverture de sortie
};

void placerBille(Bille& b, const Labyrinthe& l, const Geometrie& g);  // au centre du départ, immobile

// Avance la bille de (vx, vy) x k (k = durée de l'image / 20 ms), en petits pas de 0,5 px
// au plus ; rebond amorti contre les murs.
void avancerBille(Bille& b, const Labyrinthe& l, const Geometrie& g, float k = 1.0f);

}  // namespace labyrinthe
