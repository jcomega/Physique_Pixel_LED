#pragma once
// Jeu « Plateau » : la carte et la lave (C++ pur, sans allocation : testé sur le Mac).
//
// Plateau de 14 x 14 cases de 9 px, sans traits, avec 1 px libre tout autour (grille en plastique
// transparent posée sur l'écran, pièces et pions translucides éclairés par les cases).
// Carte tirée au hasard : herbe, zones de terre et d'eau, et un chemin de cases voisines qui part
// d'un bord et finit au bord opposé (il ne se touche jamais lui-même : on voit toujours où aller).
// Cases bonus sur le chemin : le joueur qui s'y arrête relance le dé.
// Lave : tourDeLave() à chaque tour complet. Les cases annoncées (elles clignotent) deviennent de la
// lave, puis les suivantes sont annoncées : nouveaux foyers n'importe où, et cases autour de la lave.
// Elle remplace tout (chemin et bonus compris) sauf le départ et l'arrivée, et ne dépasse jamais un
// tiers du plateau, ni LAVE_DE_SUITE cases de suite sur le chemin. Un pion touché recule jusqu'à la
// dernière case sans lave (reculer()) ; le jeu ne s'en sert pas encore.
// Le jeu ne voit pas les pions : il indique la case d'arrivée et attend la confirmation du joueur.
#include <cstdint>

namespace plateau {

constexpr int COTE = 14;        // cases par côté
constexpr int TAILLE_CASE = 9;  // px
constexpr int MARGE = 1;        // px libres au bord
constexpr int NB_CASES = COTE * COTE;
constexpr int CHEMIN_MIN = 30, CHEMIN_MAX = 50;  // longueur du chemin (cases)
constexpr int NB_BONUS = 4;
constexpr int LAVE_MAX = NB_CASES / 3;        // lave et cases annoncées comprises
constexpr int LAVE_DE_SUITE = 3;              // sur le chemin, annonces comprises : le dé passe toujours
constexpr int MAX_FOYERS = 4;                 // 2 au premier tour, puis un tous les TOURS_PAR_FOYER
constexpr int TOURS_PAR_FOYER = 3;
constexpr int AVANCE_LAVE = 22;               // % de chance de gagner chaque case voisine, par tour

enum class Terrain : uint8_t { HERBE, TERRE, EAU, CHEMIN, BONUS, LAVE };

struct Case {
  int8_t x = 0, y = 0;  // colonne, rangée (0 = en haut)
};
inline int indice(Case c) { return c.y * COTE + c.x; }
inline bool dansPlateau(int x, int y) { return x >= 0 && y >= 0 && x < COTE && y < COTE; }

class Carte {
 public:
  void generer(uint32_t graine);  // même graine = même carte (et même lave)

  Terrain terrain(Case c) const { return cases_[indice(c)]; }
  bool annoncee(Case c) const { return annonces_[indice(c)]; }  // lave au prochain tour

  int longueur() const { return longueur_; }        // cases du chemin, départ et arrivée compris
  int derniere() const { return longueur_ - 1; }
  Case etape(int k) const;                          // case numéro k du chemin (k borné)
  int avancer(int position, int pas) const;         // s'arrête sur l'arrivée si on la dépasse
  bool arrive(int position) const { return position >= derniere(); }
  bool bonus(int position) const { return terrain(etape(position)) == Terrain::BONUS; }

  bool brulee(int position) const;  // case du chemin recouverte de lave
  int reculer(int position) const;  // dernière case sans lave, en reculant (position si pas brûlée)

  void tourDeLave();
  int nbLave() const { return nbLave_; }
  int nbAnnoncees() const { return nbAnnoncees_; }

 private:
  uint32_t hasard(uint32_t n);  // 0 à n - 1
  void tracerChemin();
  void poserZone(Terrain t, int taille);
  bool couperaitLeChemin(int i) const;
  bool annoncer(int i);

  Terrain cases_[NB_CASES] = {};
  bool annonces_[NB_CASES] = {};
  Case chemin_[CHEMIN_MAX];
  int longueur_ = 0;
  int nbLave_ = 0, nbAnnoncees_ = 0, nbFoyers_ = 0, tours_ = 0;
  uint32_t etat_ = 1;
};

}  // namespace plateau
