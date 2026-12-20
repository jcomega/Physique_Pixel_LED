#pragma once
// Dessin des obus, mines et explosions dans une image RGB565 (Arène Combat, LAVE RUSH). x, y : pixels
// de l'image (largeur x hauteur).
#include <cstdint>

namespace arenecombat {

constexpr uint16_t VOYANT_MINE = 0xF904;  // rouge

void remplirRect(uint16_t* image, int largeur, int hauteur, int x, int y, int l, int h, uint16_t couleur);
// Mine de 5 px ; voyant gris tant qu'elle n'est pas armée, puis clignotant (couleur vif / sombre)
void dessinerMine(uint16_t* image, int largeur, int hauteur, int x, int y, float age, bool armee,
                  uint16_t vif = VOYANT_MINE, uint16_t sombre = 0x7800);
// Obus et sa traînée en (tx, ty)
void dessinerObus(uint16_t* image, int largeur, int hauteur, int x, int y, int tx, int ty, uint16_t couleur = 0xFE85);
// Explosion à la fraction t (0 à 1) de sa durée
void dessinerExplosion(uint16_t* image, int largeur, int hauteur, int cx, int cy, float t);

}  // namespace arenecombat
