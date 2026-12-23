#pragma once
// AVENTURE : les lieux des cristaux et les postes de contrôle, gardés avec la sauvegarde pour reprendre sans les chercher
// de nouveau (une dizaine de secondes sur la carte). C++ pur, sans allocation, testé en native.
#include <type_traits>

#include "aventure_postes.h"

namespace aventure {

// À augmenter dès qu'un changement du monde, des lieux, des parcours ou des postes les déplacerait
constexpr uint32_t VERSION_LIEUX = 6;

// Un lieu sans les cases de sa forteresse, refaites à partir du plan (poserPlan()) : la NVS n'a que 20 Ko, et il lui faut
// la place de l'ancienne version et de la nouvelle
struct LieuGarde {
  float x, y, angle;
  int32_t i0, j0, longueur;
  pixelroad::Region region;
  uint8_t plan, quart, couleurs;
  uint32_t couloir[PARCOURS_N];
};

struct LieuxGardes {
  uint32_t version = 0, graine = 0;
  int32_t nbPostes = 0;
  LieuGarde lieux[NB_REGIONS] = {};
  Poste postes[MAX_POSTES];
};
static_assert(std::is_trivially_copyable<LieuxGardes>::value, "écrit tel quel en mémoire");
static_assert(sizeof(LieuxGardes) < 3500, "ne tiendrait plus dans la NVS");

void garder(LieuxGardes& g, uint32_t graine, const RechercheLieu& recherche, const Postes& postes);
// false (rien n'est changé) : autre monde, autre version ou lieux qui ne sont plus sur leur route
bool reprendre(const LieuxGardes& g, const pixelroad::Monde& monde, RechercheLieu& recherche, Postes& postes);

}  // namespace aventure
