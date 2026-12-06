#include "arene.h"

namespace noyau {

void Arene::initialiser(void* debut, size_t taille) {
  debut_ = static_cast<uint8_t*>(debut);
  capacite_ = debut ? taille : 0;
  position_ = 0;
  pic_ = 0;
}

void* Arene::allouer(size_t taille, size_t alignement) {
  const bool puissanceDe2 = alignement != 0 && (alignement & (alignement - 1)) == 0;
  if (!estPrete() || taille == 0 || !puissanceDe2) return nullptr;

  // Alignement calculé sur l'adresse réelle (le bloc peut lui-même être mal aligné)
  const uintptr_t adresse = reinterpret_cast<uintptr_t>(debut_) + position_;
  const uintptr_t alignee = (adresse + alignement - 1) & ~static_cast<uintptr_t>(alignement - 1);
  const size_t decalage = alignee - reinterpret_cast<uintptr_t>(debut_);
  if (decalage > capacite_ || taille > capacite_ - decalage) return nullptr;  // pas assez de place

  position_ = decalage + taille;
  if (position_ > pic_) pic_ = position_;
  return debut_ + decalage;
}

}  // namespace noyau
