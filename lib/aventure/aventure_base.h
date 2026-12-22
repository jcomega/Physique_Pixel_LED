#pragma once
// AVENTURE : la base du joueur, un petit château près du départ (C++ pur, sans allocation, testé en native).
// Placée à partir du monde seul (même graine = même endroit) : terrain sans eau, sans route ni maison, le plus près
// possible du départ. Son entrée est en bas ; c'est là que le tank apparaît et dépose les cristaux.
#include "monde.h"

namespace aventure {

constexpr float BASE_DEMI_L = 21, BASE_DEMI_H = 17;  // px : murs (rectangle plein pour les tanks et les obus)
constexpr float RAYON_DEPOT = 12;                    // px autour du point de dépôt
constexpr float RAYON_PAIX = 80;                     // px autour du dépôt : pas d'ennemi, joueur intouchable

struct Base {
  float x = 0, y = 0;    // centre des murs
  float dx = 0, dy = 0;  // point de dépôt, devant l'entrée
};

// ~100 ms sur l'ESP32 au plus. false : aucune place (la base est alors au départ, tout de même)
bool placerBase(const pixelroad::Monde& monde, Base& base);

// Château dans l'image dont le coin est au point (ox, oy) du monde ; joueur : couleur des toits et du drapeau ;
// cristaux : couleur de chacun des 6 emplacements (0 = vide) ; temps (s) : drapeau, scintillement ;
// attendu : le dépôt clignote (le tank porte un cristal)
void dessinerBase(uint16_t* image, int largeur, int hauteur, int32_t ox, int32_t oy, const Base& base,
                  const uint8_t* joueur, const uint16_t cristaux[6], float temps, bool attendu);

}  // namespace aventure
