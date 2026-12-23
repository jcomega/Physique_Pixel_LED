#pragma once
// Pixel Road : nuit (C++ pur, sans allocation, testé en native).
// La nuit est choisie avant la manche : les tuiles sont peintes directement en version nuit
// (Tuiles::nuit(), rien de plus à chaque image) ; seuls les phares sont ajoutés à chaque image,
// en éclaircissant l'image assemblée dans un cône devant chaque voiture.
#include <cstdint>

namespace pixelroad {

// Couleur de nuit : assombrie et bleutée (jamais un repère d'eau)
uint16_t enNuit(uint16_t c);

// Fenêtres des bâtiments la nuit : allumées (jaune chaud) ou éteintes, au hasard du pixel du monde
constexpr uint8_t PART_FENETRES_ALLUMEES = 65;  // %
constexpr uint16_t FENETRE_ALLUMEE = (31 << 11) | (50 << 5) | 12, FENETRE_ETEINTE = (3 << 11) | (8 << 5) | 7;
uint16_t fenetreDeNuit(int32_t x, int32_t y, uint32_t graine);

// Phares : éclaircit l'image (largeur x hauteur, RGB565) dans un cône qui part de (x, y) (px de
// l'image, l'avant de la voiture) dans la direction angle (0 = vers le haut), long de portee px ;
// lumière plus forte près de la voiture et au milieu du faisceau ; intensite : 0 à 1
constexpr float PORTEE_PHARES = 50;          // voiture du joueur
constexpr float PORTEE_PHARES_TRAFIC = 24;   // voitures du trafic
constexpr float PORTEE_PHARES_POLICE = 30;   // patrouilles
constexpr float OUVERTURE_PHARES = 0.45f;    // demi-angle du faisceau (rad)
void eclairerPhares(uint16_t* image, int largeur, int hauteur, float x, float y, float angle, float portee,
                    float intensite = 1);

}  // namespace pixelroad
