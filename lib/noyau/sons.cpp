#include "sons.h"

namespace noyau {
namespace sons {

bool charger(const Stockage& stockage, Arene& arene, const char* chemin, Son& son) {
  son = Son{};
  if (!stockage.estMontee()) return false;
  return Audio::chargerSon(stockage, arene, chemin, son);
}

bool jouer(Audio& audio, const Son& son, uint32_t dureeMs) {
  if (!son.donnees || son.trames == 0) return false;
  Son extrait = son;  // l'ordre emporte une copie : on peut raccourcir sans toucher au son
  if (dureeMs > 0) {
    const uint32_t trames = (uint32_t)((uint64_t)son.frequence * dureeMs / 1000);
    if (trames < extrait.trames) extrait.trames = trames;
  }
  return audio.jouer(extrait);
}

}  // namespace sons
}  // namespace noyau
