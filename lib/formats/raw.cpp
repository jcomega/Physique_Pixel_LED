#include "raw.h"

namespace formats {

bool analyserRaw(const uint8_t* donnees, size_t taille, ImageRaw& image) {
  image = ImageRaw{};
  if (!donnees || taille < TAILLE_ENTETE_RAW) return false;
  if (reinterpret_cast<uintptr_t>(donnees) % 2 != 0) return false;  // pixels lus en 16 bits
  const uint16_t l = donnees[0] | (donnees[1] << 8);
  const uint16_t h = donnees[2] | (donnees[3] << 8);
  if (l == 0 || h == 0) return false;
  if (taille != TAILLE_ENTETE_RAW + (size_t)l * h * 2) return false;
  image.largeur = l;
  image.hauteur = h;
  image.pixels = reinterpret_cast<const uint16_t*>(donnees + TAILLE_ENTETE_RAW);
  return true;
}

}  // namespace formats
