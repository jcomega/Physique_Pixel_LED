#include "memoire_aventure.h"

#include <Preferences.h>

namespace {
const char* const NVS_ESPACE = "aventure";
const char* const CLE = "partie";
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
  nvs.end();
  return ok;
}
