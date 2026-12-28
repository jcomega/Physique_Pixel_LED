#pragma once
// AVENTURE : la montagne du volcan et sa grotte (C++ pur, sans allocation, testé en native).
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
constexpr float PLACE_DEVANT = 70, PLACE_COTE = 60;       // px sans eau ni pont devant la grotte et de chaque côté

bool surMontagne(float dx, float dy, bool ouverte = false);
bool toucheMontagne(float dx, float dy, float rayon, bool ouverte = false);  // un disque
// Ni eau (gelée non plus), ni pont, ni maison sous la montagne et devant la grotte de seuil (x, y) ; pas de rocher juste devant
bool placeMontagne(const pixelroad::Monde& monde, float x, float y);

// Image préparée une fois (preparerMontagne), puis recopiée avec sa lave qui coule, ses torches et sa grille
constexpr int MONTAGNE_IMAGE_L = 119, MONTAGNE_IMAGE_H = 68;
void preparerMontagne(uint16_t* pixels);  // MONTAGNE_IMAGE_L x MONTAGNE_IMAGE_H
// (x, y) : le seuil, dans l'image ; eteint : le monde est sauvé ; nuit : couleurs de la roche
void dessinerMontagne(uint16_t* image, int largeur, int hauteur, int x, int y, const uint16_t* pixels, float temps,
                      bool ouverte, bool eteint, const Obscurite& nuit);

}  // namespace aventure
