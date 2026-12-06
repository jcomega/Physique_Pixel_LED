#include "memoire_reglages.h"

#include <Preferences.h>

namespace noyau {

namespace {
const char* const NVS_ESPACE = "pixel";
}

void chargerReglages(reglages::Reglages& r) {
  Preferences nvs;
  if (!nvs.begin(NVS_ESPACE, true)) return;  // espace absent (premier démarrage) : défauts
  for (int c = 0; c < reglages::NB_CHAMPS; c++) {
    const reglages::Champ champ = (reglages::Champ)c;
    r.fixer(champ, nvs.getInt(reglages::cle(champ), reglages::bornes(champ).defaut));
  }
  nvs.end();
}

bool enregistrerReglages(const reglages::Reglages& r) {
  Preferences nvs;
  if (!nvs.begin(NVS_ESPACE, false)) return false;
  bool ok = true;
  for (int c = 0; c < reglages::NB_CHAMPS; c++) {
    const reglages::Champ champ = (reglages::Champ)c;
    ok &= nvs.putInt(reglages::cle(champ), r.valeur(champ)) > 0;
  }
  nvs.end();
  return ok;
}

}  // namespace noyau
