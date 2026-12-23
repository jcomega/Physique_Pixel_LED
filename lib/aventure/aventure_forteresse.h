#pragma once
// AVENTURE : la forteresse d'un cristal (C++ pur, sans allocation, testé en native).
// Trois plans de PARCOURS_N cases de 8 px (248 px), chacun tourné d'un quart de tour ou plus : des douves de lave, des
// remparts, des bâtiments, le cristal au centre, un pont devant la porte. Pierre, cour et toits aux couleurs de la
// région. Dans son enceinte elle remplace le terrain : ni eau,
// ni décor. Le bord du plan (une case) garde le terrain.
#include "aventure_parcours.h"

namespace aventure {

constexpr int COTE_FORTERESSE = PARCOURS_N * 8;  // px

// Remplit le parcours (i0 et j0 déjà donnés), sauf le couloir ; quart : 0 à 3, porte en bas pour 0 ;
// region : couleurs (pixelroad::Region)
constexpr int NB_PLANS = 3;
void poserPlan(int plan, int quart, int region, Parcours& parcours);

// Dans l'image dont le coin est au point (ox, oy) du monde. Les douves sont un fossé sombre : la lave est dessinée après
// Pont baissé. Trop long pour chaque image (~5 ms sur l'ESP32) : dessinée une fois dans une image de COTE_FORTERESSE px de
// côté dont le coin est celui du plan, puis recopiée
void dessinerForteresse(uint16_t* image, int largeur, int hauteur, int32_t ox, int32_t oy, const Parcours& parcours);
void copierForteresse(uint16_t* image, int largeur, int hauteur, int32_t ox, int32_t oy, const Parcours& parcours,
                      const uint16_t* source);
// En plus, tant que le pont est levé (après la lave)
void dessinerPontLeve(uint16_t* image, int largeur, int hauteur, int32_t ox, int32_t oy, const Parcours& parcours);

}  // namespace aventure
