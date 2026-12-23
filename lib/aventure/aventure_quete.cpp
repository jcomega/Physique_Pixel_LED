#include "aventure_quete.h"

namespace aventure {

int nbCristaux(uint8_t cristaux) { return __builtin_popcount(cristaux & TOUS_LES_CRISTAUX); }

Ameliorations ameliorations(uint8_t cristaux) {
  Ameliorations a;
  if (cristaux & 1) a.limites.vies += 1;            // campagne
  if (cristaux & 2) a.limites.obus += 2;            // forêt
  if (cristaux & 4) a.limites.retourObus = 1.8f;    // ville
  if (cristaux & 8) a.limites.mines += 2;           // lacs
  if (cristaux & 16) a.brulure = 1.4f;              // désert
  if (cristaux & 32) a.vitesse = 1.12f;             // neige
  return a;
}

int gardiensPour(uint8_t cristaux) {
  static const int NOMBRES[] = {2, 3, 3, 4, 5, 6, 6};
  return NOMBRES[nbCristaux(cristaux)];
}

int renfortsPour(uint8_t cristaux) {
  static const int NOMBRES[] = {1, 1, 2, 2, 3, 3, 3};
  return NOMBRES[nbCristaux(cristaux)];
}

const char* nomRegion(int region) {
  static const char* const NOMS[] = {"CAMPAGNE", "FORET", "VILLE", "LACS", "DESERT", "NEIGE"};
  return region >= 0 && region < NB_CRISTAUX ? NOMS[region] : "";
}

const char* nomAmelioration(int region) {
  static const char* const NOMS[] = {"1 VIE DE PLUS", "2 OBUS DE PLUS", "TIR PLUS RAPIDE",
                                     "2 MINES DE PLUS", "RESISTE A LA LAVE", "PLUS RAPIDE"};
  return region >= 0 && region < NB_CRISTAUX ? NOMS[region] : "";
}

const char* nomDanger(int region) {
  static const char* const NOMS[] = {"", "embuscades !", "police !", "ponts mines !", "la lave jaillit !", "ca glisse !"};
  return region >= 0 && region < NB_CRISTAUX ? NOMS[region] : "";
}

}  // namespace aventure
