#pragma once
// AVENTURE : les lieux des cristaux et les postes de contrôle, gardés avec la sauvegarde pour reprendre sans les chercher
// de nouveau (une dizaine de secondes sur la carte). C++ pur, sans allocation, testé en native.
#include <type_traits>

#include "aventure_postes.h"

namespace aventure {

// À augmenter dès qu'un changement du monde, des lieux, des parcours ou des postes les déplacerait
constexpr uint32_t VERSION_LIEUX = 1;

struct LieuxGardes {
  uint32_t version = 0, graine = 0;
  int32_t nbPostes = 0;
  Lieu lieux[NB_REGIONS];
  Poste postes[MAX_POSTES];
};
static_assert(std::is_trivially_copyable<LieuxGardes>::value, "écrit tel quel en mémoire");

void garder(LieuxGardes& g, uint32_t graine, const RechercheLieu& recherche, const Postes& postes);
// false (rien n'est changé) : autre monde, autre version ou lieux qui ne sont plus sur leur route
bool reprendre(const LieuxGardes& g, const pixelroad::Monde& monde, RechercheLieu& recherche, Postes& postes);

}  // namespace aventure
