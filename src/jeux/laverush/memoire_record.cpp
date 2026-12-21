#include "memoire_record.h"

#include <Preferences.h>

namespace {
const char* const NVS_ESPACE = "laverush";
}

void chargerRecord(laverush::Record& r) {
  r = laverush::Record();
  Preferences nvs;
  if (!nvs.begin(NVS_ESPACE, true)) return;  // espace absent : pas encore de record
  r.fixer(nvs.getInt("score", 0), nvs.getFloat("duree", 0));
  nvs.end();
}

bool enregistrerRecord(const laverush::Record& r) {
  Preferences nvs;
  if (!nvs.begin(NVS_ESPACE, false)) return false;
  const bool ok = nvs.putInt("score", r.score) > 0 && nvs.putFloat("duree", r.duree) > 0;
  nvs.end();
  return ok;
}
