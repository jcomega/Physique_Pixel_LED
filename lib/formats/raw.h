#pragma once
// Images .raw : en-tête de 4 octets (largeur puis hauteur, entiers 16 bits petit-boutistes)
// suivi des pixels en RGB565 (16 bits petit-boutistes, ligne par ligne, de haut en bas).
// Exemple : icône 32 x 32 = 4 + 32 x 32 x 2 = 2052 octets.
// Les pixels s'utilisent directement depuis le fichier chargé en mémoire (par ex.
// gfx.drawRGBBitmap(x, y, image.pixels, image.largeur, image.hauteur)).
// C++ pur, testé en native.
#include <cstddef>
#include <cstdint>

namespace formats {

struct ImageRaw {
  uint16_t largeur = 0;
  uint16_t hauteur = 0;
  const uint16_t* pixels = nullptr;  // largeur x hauteur pixels, dans le tampon fourni
};

constexpr size_t TAILLE_ENTETE_RAW = 4;

// Vérifie l'en-tête : largeur et hauteur non nulles, taille du fichier exacte
// (4 + largeur x hauteur x 2). `donnees` doit être aligné sur 2 octets (tampon de l'arène,
// ps_malloc…). Retourne false sinon.
bool analyserRaw(const uint8_t* donnees, size_t taille, ImageRaw& image);

}  // namespace formats
