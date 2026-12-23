#pragma once
// Dessin d'une voiture vue de dessus dans une image RGB565 (Pixel Road, Arène Combat).
#include <cstdint>

namespace pixelroad {

// Voiture centrée en (cx, cy) (pixels de l'image largeur x hauteur), tournée de angle (0 = vers le
// haut) ; echelle 1 = 12 x 6 px (plus grande que sa boîte de collision de 10 x 5, pour être bien
// visible), contour sombre, vitres claires, phares, feux et ombre portée vers le bas à droite ;
// couleur (r, g, b) de la carrosserie ; toit : couleur (r, g, b) du toit, sinon la carrosserie
// éclaircie ; nuit : carrosserie et vitres plus sombres, phares et feux bien visibles
void dessinerVoiture(uint16_t* image, int largeur, int hauteur, float cx, float cy, float angle, float echelle,
                     const uint8_t* couleur, const uint8_t* toit = nullptr, bool nuit = false);

// Voiture de police : bleu nuit à toit blanc, gyrophare de 2 pixels de chaque côté du toit qui alterne rouge et bleu
// (temps en s), halo au sol la nuit
void dessinerPatrouille(uint16_t* image, int largeur, int hauteur, float cx, float cy, float angle, float temps, bool nuit);

// Couleur (r, g, b) assombrie (facteur < 1) ou éclaircie (part de blanc), en RGB565
uint16_t teinte(const uint8_t* couleur, float facteur = 1, float blanc = 0);

}  // namespace pixelroad
