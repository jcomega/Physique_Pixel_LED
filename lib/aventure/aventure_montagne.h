#pragma once
// AVENTURE : l'île du volcan, sa montagne et sa grotte (C++ pur, sans allocation, testé en native).
// L'île cache le monde dessous (routes, eau, décor) : montagne au fond, terre devant la grotte, eau tout autour, et un
// seul pont, face à la grotte.
// Vue de face, comme le château : pleine pour les tanks et les obus. (dx, dy) = position par rapport au seuil de la
// grotte, au milieu de la base ; la montagne monte vers les dy négatifs. La grille de la grotte s'ouvre quand le chef
// est détruit : le tank y entre.
#include "aventure_jour.h"
#include "monde.h"

namespace aventure {

constexpr float MONTAGNE_H = 66, MONTAGNE_DEMI_L = 57;    // px : hauteur, demi-largeur à la base
constexpr float GROTTE_DEMI_L = 12, GROTTE_FOND = 14;     // px : entrée, profondeur où un tank peut aller
constexpr float GROTTE_ATTEINTE = 6;                      // px derrière le seuil : le joueur est entré
constexpr float MONTAGNE_CRATERE = 60;                    // px au-dessus du seuil : milieu du cratère
constexpr float ILE_RAYON = 106;                          // px : bord de l'eau, à quelques px près
constexpr float PONT_DEMI_L = 11, PONT_DEBUT = 60, PONT_FIN = 116;  // px : devant le seuil

enum class SolIle : uint8_t { DEHORS, EAU, TERRE, PONT };
SolIle solIle(float dx, float dy);

bool surMontagne(float dx, float dy, bool ouverte = false);
bool toucheMontagne(float dx, float dy, float rayon, bool ouverte = false);  // un disque
// Le bout du pont de l'île de seuil (x, y) arrive sur la terre ferme : ni eau, ni pont, ni maison, ni rocher
bool placeIle(const pixelroad::Monde& monde, float x, float y);

// Image préparée une fois (preparerMontagne), puis recopiée avec sa lave qui coule, ses torches et sa grille
constexpr int MONTAGNE_IMAGE_L = 119, MONTAGNE_IMAGE_H = 68;
void preparerMontagne(uint16_t* pixels);  // MONTAGNE_IMAGE_L x MONTAGNE_IMAGE_H
// (x, y) : le seuil, dans l'image ; eteint : le monde est sauvé ; nuit : couleurs de la roche
void dessinerMontagne(uint16_t* image, int largeur, int hauteur, int x, int y, const uint16_t* pixels, float temps,
                      bool ouverte, bool eteint, const Obscurite& nuit);

// L'île, sans la montagne, préparée une fois ; eau : les 4 nuances de l'image en cours (couleursEau)
constexpr int ILE_COTE = 239;
void preparerIle(uint16_t* pixels);  // ILE_COTE x ILE_COTE
void dessinerIle(uint16_t* image, int largeur, int hauteur, int x, int y, const uint16_t* pixels, const uint16_t eau[4]);

}  // namespace aventure
