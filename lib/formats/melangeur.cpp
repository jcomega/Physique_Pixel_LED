#include "melangeur.h"

namespace formats {

namespace {
float borner(float v, float bas, float haut) { return v < bas ? bas : (v > haut ? haut : v); }
}  // namespace

void Melangeur::jouer(int voix, const int16_t* donnees, uint32_t trames, uint32_t frequence, uint16_t canaux,
                      float volume, bool boucle) {
  if (voix < 0 || voix >= NB_VOIX) return;
  Voix& v = voix_[voix];
  if (!donnees || trames == 0 || frequence == 0 || canaux < 1 || canaux > 2) {
    v.active = false;
    return;
  }
  v.donnees = donnees;
  v.trames = trames;
  v.canaux = canaux;
  v.position = 0;
  v.pasBase = (uint32_t)(((uint64_t)frequence << 16) / FREQUENCE_SORTIE);
  v.pas = v.pasBase;
  v.gain = (int32_t)(borner(volume, 0, 1) * 256 + 0.5f);
  v.boucle = boucle;
  v.ouvert = false;
  v.active = true;
}

void Melangeur::allonger(int voix, uint32_t trames, bool ouvert) {
  if (voix < 0 || voix >= NB_VOIX || trames < voix_[voix].trames) return;
  voix_[voix].trames = trames;
  voix_[voix].ouvert = ouvert;
}

void Melangeur::regler(int voix, float volume, float vitesse) {
  if (voix < 0 || voix >= NB_VOIX) return;
  Voix& v = voix_[voix];
  v.gain = (int32_t)(borner(volume, 0, 1) * 256 + 0.5f);
  v.pas = (uint32_t)(v.pasBase * borner(vitesse, 0, VITESSE_MAX) + 0.5f);
}

void Melangeur::arreter(int voix) {
  if (voix >= 0 && voix < NB_VOIX) voix_[voix].active = false;
}

void Melangeur::arreterTout() {
  for (Voix& v : voix_) v.active = false;
}

bool Melangeur::active(int voix) const { return voix >= 0 && voix < NB_VOIX && voix_[voix].active; }

bool Melangeur::actif() const {
  for (const Voix& v : voix_)
    if (v.active) return true;
  return false;
}

float Melangeur::progression(int voix) const {
  if (!active(voix)) return 0;
  const Voix& v = voix_[voix];
  return (float)(v.position >> 16) / v.trames;
}

uint32_t Melangeur::position(int voix) const {
  return active(voix) ? (uint32_t)(voix_[voix].position >> 16) : 0;
}

void Melangeur::remplir(int16_t* sortie, size_t trames) {
  for (size_t t = 0; t < trames; t++) {
    int32_t somme[2] = {0, 0};
    for (Voix& v : voix_) {
      if (!v.active) continue;
      uint32_t i = (uint32_t)(v.position >> 16);
      if (i >= v.trames) {
        if (v.ouvert) continue;  // en attente de la suite
        if (!v.boucle) {
          v.active = false;
          continue;
        }
        v.position %= (uint64_t)v.trames << 16;
        i = (uint32_t)(v.position >> 16);
      }
      // Trame suivante : la première en boucle, sinon la dernière (pas de lecture hors du son)
      const uint32_t suivante = i + 1 < v.trames ? i + 1 : (v.boucle ? 0 : i);
      const int32_t fraction = (int32_t)(v.position & 0xFFFF);
      for (int c = 0; c < 2; c++) {
        const int canal = v.canaux == 2 ? c : 0;
        const int32_t a = v.donnees[i * v.canaux + canal], b = v.donnees[suivante * v.canaux + canal];
        const int32_t e = a + (((b - a) * fraction) >> 16);
        somme[c] += (e * v.gain) >> 8;
      }
      v.position += v.pas;
    }
    for (int c = 0; c < 2; c++) {
      const int32_t s = somme[c] > 32767 ? 32767 : (somme[c] < -32768 ? -32768 : somme[c]);
      sortie[t * 2 + c] = (int16_t)s;
    }
  }
}

}  // namespace formats
