#pragma once
// Dessin de la carte du jeu « Plateau » dans une image 128 x 128 RGB565 (C++ pur, sans allocation).
// Herbe verte, terre brune, chemin clair, bonus violet, départ blanc, arrivée dorée ; eau et lave
// animées ; case annoncée : elle clignote entre son terrain et l'orange de la lave.
#include "plateau.h"

namespace plateau {

constexpr int COTE_IMAGE = 128;

constexpr uint16_t couleur565(int r, int g, int b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

// Toute l'image, bord de 1 px compris (noir)
void dessinerCarte(uint16_t* image, const Carte& carte, uint32_t ms);
// n pixels de lave animée à partir du point (x, y) du décor (aussi pour LAVE RUSH)
void ligneLave(uint16_t* dest, int x, int y, int n, uint32_t ms);
// Une case d'une seule couleur
void remplirCase(uint16_t* image, Case c, uint16_t couleur);
// Bord de 1 px autour du plateau (couleur du joueur dont c'est le tour)
void dessinerBord(uint16_t* image, uint16_t couleur);
// Case où se trouvent n pions (1 à 4) : une bande par couleur, entourées de blanc (un pion rouge
// reste visible au milieu de la lave)
void dessinerPions(uint16_t* image, Case c, const uint16_t* couleurs, int n);

// Clignotement : vrai la moitié du temps, 2 fois par seconde
inline bool clignoteAllume(uint32_t ms) { return (ms / 250) % 2 == 0; }

}  // namespace plateau
