#pragma once
// Court-Circuit : dessins dans une image RGB565 (C++ pur : aperçu possible sur le Mac).
// Une case fait 6 px (2 joueurs) ou 7 px (1 joueur) ; tout est borné à l'image.
#include <cstdint>

#include "partie.h"

namespace courtcircuit {

struct Image {
  uint16_t* pixels;
  int largeur, hauteur;
  void point(int x, int y, uint16_t c) {
    if (x >= 0 && y >= 0 && x < largeur && y < hauteur) pixels[y * largeur + x] = c;
  }
  void rect(int x, int y, int l, int h, uint16_t c) {
    for (int b = y; b < y + h; b++)
      for (int a = x; a < x + l; a++) point(a, b, c);
  }
};

constexpr uint16_t couleur565(uint8_t r, uint8_t g, uint8_t b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}
// Couleur de jeu 0 à NB_COULEURS - 1 : 0 sombre, 1 normale, 2 claire
uint16_t teinteJeu(int couleur, int nuance);

// Fond fixe : circuit imprimé (pistes, pastilles) sur toute l'image
void peindreCircuit(Image& image);
// Assombrit une zone à force / 16 (le circuit reste visible derrière les textes)
void assombrir(Image& image, int x, int y, int l, int h, int force);
// Cadre de la grille (le circuit y reste visible, très atténué) dont le coin haut gauche est en (x, y), cases de t px ;
// liseré à la couleur donnée
void peindreCadre(Image& image, int x, int y, int t, uint16_t lisere);

// La grille : bugs animés, LED, résistances, cases qui grillent, pièce et son repère au sol
void dessinerGrille(Image& image, int x, int y, int t, const Partie& partie, float temps);
// La pièce suivante, couchée, coin haut gauche en (x, y)
void dessinerApercu(Image& image, int x, int y, int t, const Piece& piece, float temps);
// Un bug de 6 x 6 agrandi (coin haut gauche en (x, y))
void dessinerBug(Image& image, int x, int y, int couleur, int echelle, int pose);
// Condensateur : barre remplie à charge / CHARGE_MAX, de bas en haut (ou de gauche à droite)
void dessinerJauge(Image& image, int x, int y, int l, int h, int charge, float temps);
// Petit éclair de 5 x 7 (devant le condensateur) et étoile de 7 x 7 (manche gagnée)
void dessinerEclair(Image& image, int x, int y, uint16_t couleur);
void dessinerEtoile(Image& image, int x, int y, uint16_t couleur);

}  // namespace courtcircuit
