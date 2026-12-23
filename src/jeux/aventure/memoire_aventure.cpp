#include "memoire_aventure.h"

#include <Preferences.h>

namespace {
const char* const NVS_ESPACE = "aventure";
const char* const CLE = "partie2";  // « partie » : petites régions, les lieux ne sont plus les mêmes
const char* const CLE_LIEUX = "lieux";
}  // namespace

aventure::Sauvegarde chargerAventure() {
  aventure::Sauvegarde s;
  Preferences nvs;
  if (!nvs.begin(NVS_ESPACE, true)) return s;  // espace absent : jamais joué
  if (nvs.getBytesLength(CLE) != sizeof(s) || nvs.getBytes(CLE, &s, sizeof(s)) != sizeof(s)) s = aventure::Sauvegarde();
  nvs.end();
  return s;
}

bool enregistrerAventure(const aventure::Sauvegarde& s) {
  Preferences nvs;
  if (!nvs.begin(NVS_ESPACE, false)) return false;
  const bool ok = nvs.putBytes(CLE, &s, sizeof(s)) == sizeof(s);
  nvs.remove("partie");
  nvs.end();
  return ok;
}

bool chargerLieux(aventure::LieuxGardes& g) {
  Preferences nvs;
  if (!nvs.begin(NVS_ESPACE, true)) return false;
  const bool ok = nvs.getBytesLength(CLE_LIEUX) == sizeof(g) && nvs.getBytes(CLE_LIEUX, &g, sizeof(g)) == sizeof(g);
  nvs.end();
  return ok;
}

bool enregistrerLieux(const aventure::LieuxGardes& g) {
  Preferences nvs;
  if (!nvs.begin(NVS_ESPACE, false)) return false;
  const bool ok = nvs.putBytes(CLE_LIEUX, &g, sizeof(g)) == sizeof(g);
  nvs.end();
  return ok;
}
