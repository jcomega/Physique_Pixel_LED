#pragma once
// Jeu « Evasion » (étape 9) : terrain sans murs intérieurs, bille à faire sortir, ennemi
// qui se déplace selon le bruit de la pièce. C++ pur, sans allocation : testé sur le Mac.
//
// Terrain : tout l'écran, cadre de 1 px (pixels 0 et 127), une ouverture de sortie de
// LARGEUR_SORTIE px sur un des 4 bords. La bille (même structure et même principe que le
// labyrinthe : petits pas, rebond) ne sort que bien en face de l'ouverture.
// Ennemi : apparaît contre le bord, à côté de la sortie ; avance droit vers la bille, à une
// vitesse qui dépend du bruit : immobile sous le seuil, de plus en plus vite au-dessus.
#include "labyrinthe.h"

namespace evasion {

using labyrinthe::Bille;
using labyrinthe::Direction;

constexpr int PIXELS = 128;
constexpr int LARGEUR_SORTIE = 12;
constexpr float RAYON_BILLE = 3.5f;       // demi-largeur physique (dessinée avec un rayon de 3)
constexpr float RAYON_ENNEMI = 5.0f;
constexpr float VITESSE_MAX_ENNEMI = 1.6f;  // px par image de 20 ms (la bille va jusqu'à 2,5)
constexpr float PLAGE_BRUIT_DB = 30.0f;     // vitesse maximale à seuil + 30 dB

struct Terrain {
  Direction cote = labyrinthe::HAUT;  // bord de la sortie
  int debut = 58, fin = 69;           // pixels de l'ouverture le long de ce bord (inclus)
};

// Sortie tirée au hasard (bord et position, loin des coins)
Terrain creerTerrain(uint32_t hasard);

void placerBille(Bille& b);  // au centre, immobile
// Avance la bille de (vx, vy) x k (k = durée de l'image / 20 ms) ; b.sortie une fois dehors
void avancerBille(Bille& b, const Terrain& t, float k = 1.0f);

struct Ennemi {
  float x = 0, y = 0;
  float dirX = 1, dirY = 0;  // dernière direction (pour tourner la bouche)
};

void placerEnnemi(Ennemi& e, const Terrain& t);  // contre le bord, juste à côté de la sortie

// Vitesse selon le bruit (dBFS) : 0 sous le seuil, puis proportionnelle jusqu'à seuil + 30 dB
float vitesseEnnemi(float niveauDb, float seuilDb);

// Avance vers (cibleX, cibleY) de vitesse x k pixels, sans sortir du cadre
void avancerEnnemi(Ennemi& e, float cibleX, float cibleY, float vitesse, float k = 1.0f);

// La bille est-elle attrapée ?
bool attrape(const Bille& b, const Ennemi& e);

}  // namespace evasion
