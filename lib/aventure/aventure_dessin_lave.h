#pragma once
// AVENTURE : dessin de la lave et du tank dans une image RGB565 (C++ pur, sans allocation).
#include <cstdint>

#include "aventure_partie.h"

namespace aventure {

// Lave et cases annoncées (clignotent en orange) par-dessus le décor déjà copié dans l'image
// largeur x hauteur, dont le coin est au point (ox, oy) du monde. eau : les 4 nuances d'eau de
// cette image (pixelroad::couleursEau()), que la lave ne recouvre pas
void dessinerLave(uint16_t* image, int largeur, int hauteur, int32_t ox, int32_t oy, const Lave& lave,
                  const uint16_t eau[4], uint32_t ms);

// Tank centré en (cx, cy), tourné de angle (0 = vers le haut) : chenilles (elles défilent avec
// distance, en px), caisse et tourelle à la couleur (r, g, b), canon vers l'avant, ombre
void dessinerTank(uint16_t* image, int largeur, int hauteur, float cx, float cy, float angle, float distance,
                  const uint8_t* couleur, float echelle = 1);

// Cœur de 7 x 6 px (vie) ; plein ou perdu
void dessinerCoeur(uint16_t* image, int largeur, int hauteur, int x, int y, bool plein);

// Caisse surprise de 9 x 9 px centrée en (cx, cy) : bois et « ? », bord qui brille de temps en temps ;
// dorée (super bonus) : tout en or, scintille plus vite
void dessinerCaisse(uint16_t* image, int largeur, int hauteur, int cx, int cy, float age, bool doree);

// « ? » jaune de 5 x 7 px à contour noir, centré en (cx, cy) : ennemi qui porte une caisse
void dessinerPointInterrogation(uint16_t* image, int largeur, int hauteur, int cx, int cy);

// Méga-obus : boule de feu de 9 px centrée en (cx, cy), qui palpite
void dessinerBouleDeFeu(uint16_t* image, int largeur, int hauteur, int cx, int cy, float age);

// Cristal de 9 x 11 px centré en (cx, cy), à contour noir ; temps (s) : reflet qui passe et étincelles
// Le volcan, centré en (cx, cy) : cône sombre, cratère rouge qui bat et fumée ; éteint : cratère gris, sans fumée
void dessinerVolcan(uint16_t* image, int largeur, int hauteur, int cx, int cy, float temps, bool eteint);
void dessinerCristal(uint16_t* image, int largeur, int hauteur, int cx, int cy, uint16_t couleur, float temps);

}  // namespace aventure
