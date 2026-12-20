#pragma once
// Toile : surface de dessin Adafruit GFX (texte, formes) sur une image RGB565 en mémoire,
// pour les jeux qui préparent toute l'image avant Ecran::envoyerImage(). Dessiner en mémoire
// est bien plus rapide que sur l'écran (gfx()). Même police que l'écran (6 x 8 px, sans accent).
#include <Adafruit_GFX.h>

namespace noyau {

class Toile : public Adafruit_GFX {
 public:
  Toile(int16_t largeur, int16_t hauteur) : Adafruit_GFX(largeur, hauteur) { setTextWrap(false); }

  void attacher(uint16_t* image) { image_ = image; }  // image largeur x hauteur, ligne après ligne
  uint16_t* image() const { return image_; }

  void drawPixel(int16_t x, int16_t y, uint16_t couleur) override {
    if (image_ && x >= 0 && y >= 0 && x < _width && y < _height) image_[y * _width + x] = couleur;
  }

  // Texte entouré d'un contour d'1 px (lisible sur n'importe quel fond), taille 1 ou plus
  void texteContour(int16_t x, int16_t y, const char* texte, uint16_t couleur, uint16_t contour);
  // Flèche au bord de l'image vers la direction (dx, dy) depuis le centre, contour noir (Pixel Road, LAVE RUSH)
  void flecheBord(float dx, float dy, uint16_t couleur);
  // Largeur en pixels d'un texte à la taille courante
  int16_t largeurTexte(const char* texte) const;

 private:
  uint16_t* image_ = nullptr;
};

}  // namespace noyau
