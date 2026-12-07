#pragma once
// Jeu « Evasion » (étape 9) : faire sortir sa bille d'un terrain semé de quelques murs,
// malgré un ennemi qui réagit au bruit de la pièce. C++ pur, sans allocation : testé sur le Mac.
//
// Terrain : grille de 8 x 8 cases de 16 px (géométrie du labyrinthe, cadre sur les bords de
// l'écran). Un vrai labyrinthe est généré (lib/labyrinthe) puis on ne garde qu'une partie de
// ses murs intérieurs : enlever des murs ne fait qu'ouvrir des passages, la sortie (ouverture
// d'une case du bord) reste donc toujours atteignable. Le centre de l'écran est dégagé.
// Physique libre : chaque mur est un rectangle de 1 px (bouts compris) ; la bille roule
// librement, glisse le long des murs et rebondit. L'ennemi est bloqué par les mêmes murs.
// Ennemi : apparaît au centre de la case voisine de la sortie (le long du bord) ; cherche le
// plus court chemin de case en case vers la bille ; vitesse selon le bruit (immobile sous le
// seuil, de plus en plus vite au-dessus).
#include "labyrinthe.h"

namespace evasion {

using labyrinthe::Bille;
using labyrinthe::Direction;

constexpr int PIXELS = 128;
constexpr int TAILLE_CASE = 16;              // 8 x 8 cases
constexpr int MAX_MURS = 160;                // rectangles de murs (cadre compris)
constexpr float RAYON_BILLE = 3.5f;          // demi-largeur physique (dessinée avec un rayon de 3)
constexpr float RAYON_ENNEMI = 5.0f;
constexpr float VITESSE_MAX_ENNEMI = 1.6f;   // px par image de 20 ms (la bille va jusqu'à 2,5)
constexpr float PLAGE_BRUIT_DB = 30.0f;      // vitesse maximale à seuil + 30 dB

// Quantité de murs gardée, choisie avant chaque partie
enum Densite : uint8_t { PEU, MOYEN, BEAUCOUP, NB_DENSITES };
int pourcentMurs(Densite d);    // part des murs intérieurs du labyrinthe gardée : 20, 35, 50 %
const char* nomDensite(Densite d);  // "PEU", "MOYEN", "BEAUCOUP"

struct Mur {
  int16_t x0, y0, x1, y1;  // pixels couverts (bornes incluses)
};

struct Terrain {
  labyrinthe::Geometrie geo;   // 8 cases de 16 px
  labyrinthe::Labyrinthe lab;  // murs restants (pour le chemin de l'ennemi) et sortie
  Mur murs[MAX_MURS];
  int nbMurs = 0;
  Direction cote = labyrinthe::HAUT;  // bord de la sortie
  int debut = 0, fin = 0;             // pixels de l'ouverture le long de ce bord (inclus)

  // Nouveau terrain : même graine et même densité = même terrain
  void creer(uint32_t graine, Densite densite);
  // Un carré de demi-côté r centré en (x, y) touche-t-il un mur ?
  bool touche(float x, float y, float r) const;
  int caseDe(float c) const;  // colonne ou rangée (0 à 7) contenant la coordonnée c
};

void placerBille(Bille& b);  // au centre, immobile
// Avance la bille de (vx, vy) x k (k = durée de l'image / 20 ms) ; b.sortie une fois dehors
void avancerBille(Bille& b, const Terrain& t, float k = 1.0f);

struct Ennemi {
  float x = 0, y = 0;
  float dirX = 1, dirY = 0;  // dernière direction (pour tourner la bouche)
};

constexpr int MAX_ENNEMIS = 4;
// Ennemi numéro rang (0 à 3) au centre d'une case près de la sortie : 0 = voisine le long du
// bord, 1 = voisine de l'autre côté, 2 = juste devant la sortie (vers l'intérieur), 3 = la
// suivante le long du bord (près d'un coin : la place libre suivante)
void placerEnnemi(Ennemi& e, const Terrain& t, int rang = 0);

// Vitesse selon le bruit (dBFS) : 0 sous le seuil, puis proportionnelle jusqu'à seuil + 30 dB
float vitesseEnnemi(float niveauDb, float seuilDb);

// Avance vers la bille de vitesse x k pixels, par le plus court chemin entre les murs
void avancerEnnemi(Ennemi& e, const Terrain& t, const Bille& b, float vitesse, float k = 1.0f);

// La bille est-elle attrapée ?
bool attrape(const Bille& b, const Ennemi& e);

}  // namespace evasion
