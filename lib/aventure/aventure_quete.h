#pragma once
// AVENTURE : ce que rapportent les cristaux, et la partie à sauvegarder (C++ pur, testé en native).
// cristaux : un bit par région gagnée, dans l'ordre de pixelroad::Region.
#include <cstdint>

#include "aventure_combat.h"

namespace aventure {

constexpr int NB_CRISTAUX = 6;
constexpr uint8_t TOUS_LES_CRISTAUX = (1 << NB_CRISTAUX) - 1;
int nbCristaux(uint8_t cristaux);

// Le tank selon les cristaux gagnés
struct Ameliorations {
  Limites limites;                  // vies et munitions
  float brulure = 0.9f;             // s entre deux vies perdues dans la lave
  float vitesse = 1;
};
Ameliorations ameliorations(uint8_t cristaux);

int gardiensPour(uint8_t cristaux);        // 2 au premier cristal, 6 au dernier, dans n'importe quel ordre
int renfortsPour(uint8_t cristaux);        // tanks qui sortent quand on prend le cristal : 1 au premier, 3 aux derniers
const char* nomRegion(int region);         // sans accent, pour l'écran
const char* nomAmelioration(int region);
const char* nomDanger(int region);         // "" : aucun

// Le monde et les lieux sont recalculés à partir de la graine
struct Sauvegarde {
  uint32_t graine = 0;
  uint8_t cristaux = 0;
  uint8_t finie = 0;
  bool aContinuer() const { return cristaux != 0 && cristaux <= TOUS_LES_CRISTAUX && !finie; }
};

}  // namespace aventure
