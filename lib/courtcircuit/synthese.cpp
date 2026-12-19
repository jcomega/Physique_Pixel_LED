// Optimisé pour la vitesse sur l'ESP32 (le projet est compilé en -Os)
#if defined(ESP_PLATFORM)
#pragma GCC optimize("O2")
#endif
#include "synthese.h"

#include <cstring>

namespace courtcircuit {

namespace {
constexpr uint32_t F = FREQUENCE_SONS;
enum class Onde : uint8_t { CARREE, FINE, TRIANGLE, BRUIT };  // FINE : carrée à 25 %

// Note d'un son : de f0 à f1 (Hz, glissement), début et durée en ms, volume 0 à 100, qui s'éteint
struct Note {
  Onde onde;
  uint16_t f0, f1, debut, duree;
  uint8_t volume;
};

// Ajoute une note dans la sortie (n échantillons). Attaque de 2 ms, puis extinction régulière
void ajouter(int16_t* s, uint32_t n, Onde onde, float f0, float f1, uint32_t debut, uint32_t duree, int volume) {
  if (debut >= n || duree == 0) return;
  if (debut + duree > n) duree = n - debut;
  const float tour = 4294967296.0f / F;
  uint32_t phase = 0, bruit = 0x1234567u;
  int32_t valeurBruit = 0;
  const uint32_t pas0 = (uint32_t)(f0 * tour);
  const int32_t glisse = (int32_t)((f1 - f0) * tour / (float)duree);
  uint32_t pas = pas0;
  const int32_t crete = volume * 327;  // volume 100 = pleine échelle
  const uint32_t attaque = F / 500;
  const int32_t baisse = (int32_t)((1u << 30) / duree);  // enveloppe de 2^30 à 0
  int32_t env = 1 << 30;
  for (uint32_t i = 0; i < duree; i++, env -= baisse, pas += (uint32_t)glisse) {
    const uint32_t avant = phase;
    phase += pas;
    int32_t v;  // -32768 à 32767
    switch (onde) {
      case Onde::CARREE: v = phase < 0x80000000u ? 32767 : -32768; break;
      case Onde::FINE: v = phase < 0x40000000u ? 32767 : -16384; break;
      case Onde::TRIANGLE: {
        const int32_t t = (int32_t)(phase >> 15);  // 0 à 131071
        v = t < 65536 ? t - 32768 : 98303 - t;
        break;
      }
      default:
        if (phase < avant || i == 0) {  // nouvelle valeur à chaque tour
          bruit ^= bruit << 13;
          bruit ^= bruit >> 17;
          bruit ^= bruit << 5;
          valeurBruit = (int32_t)(bruit >> 16) - 32768;
        }
        v = valeurBruit;
        break;
    }
    int32_t e = env >> 15;  // 0 à 32768
    if (i < attaque) e = e * (int32_t)i / (int32_t)attaque;
    const int32_t x = s[debut + i] + ((v * ((crete * e) >> 15)) >> 15);
    s[debut + i] = (int16_t)(x > 32000 ? 32000 : x < -32000 ? -32000 : x);
  }
}

// ---------- Effets ----------
const Note DEPLACE[] = {{Onde::FINE, 520, 440, 0, 28, 34}};
const Note TOURNE[] = {{Onde::FINE, 620, 930, 0, 45, 34}};
const Note POSE[] = {{Onde::TRIANGLE, 190, 70, 0, 90, 80}, {Onde::BRUIT, 3000, 900, 0, 30, 26}};
// Grésillement électrique : bruit haché et sifflement qui descend
const Note GRILLE[] = {{Onde::BRUIT, 7000, 2500, 0, 70, 46},    {Onde::FINE, 1400, 500, 0, 120, 30},
                       {Onde::BRUIT, 6000, 2000, 90, 60, 40},   {Onde::FINE, 1100, 300, 110, 140, 28},
                       {Onde::BRUIT, 5000, 1200, 180, 120, 34}};
// Arpège qui monte
const Note CHAINE[] = {{Onde::CARREE, 440, 440, 0, 80, 32},    {Onde::CARREE, 554, 554, 70, 80, 32},
                       {Onde::CARREE, 659, 659, 140, 80, 34},  {Onde::CARREE, 880, 880, 210, 260, 36},
                       {Onde::FINE, 1760, 1760, 210, 260, 16}};
// Décharge : claquement, puis grondement
const Note ECLAIR[] = {{Onde::BRUIT, 8000, 3000, 0, 180, 70},   {Onde::FINE, 2400, 120, 0, 260, 38},
                       {Onde::BRUIT, 1800, 300, 120, 520, 56},  {Onde::TRIANGLE, 110, 45, 60, 600, 60}};
const Note RESISTANCES[] = {{Onde::CARREE, 160, 120, 0, 150, 40}, {Onde::CARREE, 140, 90, 170, 240, 42}};
const Note CHARGE[] = {{Onde::FINE, 300, 1500, 0, 340, 34}, {Onde::TRIANGLE, 1500, 1500, 330, 220, 46}};
const Note DEPART[] = {{Onde::CARREE, 440, 440, 0, 140, 32},
                       {Onde::CARREE, 440, 440, 350, 140, 32},
                       {Onde::CARREE, 880, 880, 700, 400, 34}};
const Note GAGNE[] = {{Onde::CARREE, 523, 523, 0, 130, 32},     {Onde::CARREE, 659, 659, 120, 130, 32},
                      {Onde::CARREE, 587, 587, 240, 130, 32},   {Onde::CARREE, 784, 784, 360, 130, 32},
                      {Onde::CARREE, 988, 988, 480, 200, 32},   {Onde::CARREE, 880, 880, 690, 100, 30},
                      {Onde::CARREE, 1047, 1047, 800, 800, 34}, {Onde::FINE, 659, 659, 800, 800, 22},
                      {Onde::TRIANGLE, 131, 131, 0, 460, 44},   {Onde::TRIANGLE, 98, 98, 480, 310, 44},
                      {Onde::TRIANGLE, 131, 131, 800, 800, 44}};
const Note PERDU[] = {{Onde::CARREE, 392, 370, 0, 260, 34},   {Onde::CARREE, 311, 294, 260, 260, 34},
                      {Onde::CARREE, 247, 110, 520, 900, 36}, {Onde::TRIANGLE, 98, 49, 520, 900, 50},
                      {Onde::BRUIT, 900, 200, 520, 700, 20}};
const Note BIP[] = {{Onde::CARREE, 660, 660, 0, 220, 40}, {Onde::TRIANGLE, 660, 660, 0, 220, 40}};
const Note BIP_DEPART[] = {{Onde::CARREE, 1320, 1320, 0, 700, 40}, {Onde::TRIANGLE, 1320, 1320, 0, 700, 40}};
const Note VIDE[] = {{Onde::BRUIT, 6000, 3000, 0, 40, 75}, {Onde::FINE, 900, 700, 0, 30, 25},
                     {Onde::BRUIT, 4000, 2000, 95, 55, 70}, {Onde::FINE, 650, 500, 95, 40, 25}};

struct Liste {
  const Note* notes;
  int nb;
};
#define LISTE(x) {x, (int)(sizeof(x) / sizeof(x[0]))}
const Liste LISTES[] = {LISTE(DEPLACE), LISTE(TOURNE),      LISTE(POSE),   LISTE(GRILLE), LISTE(CHAINE), LISTE(ECLAIR),
                        LISTE(RESISTANCES), LISTE(CHARGE), LISTE(DEPART), LISTE(GAGNE),  LISTE(PERDU),
                        LISTE(BIP), LISTE(BIP_DEPART), LISTE(VIDE)};
#undef LISTE

}  // namespace

uint32_t tramesSon(Effet effet) {
  const Liste& l = LISTES[(int)effet];
  uint32_t fin = 0;
  for (int k = 0; k < l.nb; k++) {
    const uint32_t f = l.notes[k].debut + l.notes[k].duree;
    if (f > fin) fin = f;
  }
  return fin * F / 1000;
}

void synthetiser(Effet effet, int16_t* s) {
  const uint32_t n = tramesSon(effet);
  memset(s, 0, n * sizeof(int16_t));
  const Liste& l = LISTES[(int)effet];
  for (int k = 0; k < l.nb; k++) {
    const Note& x = l.notes[k];
    ajouter(s, n, x.onde, x.f0, x.f1, x.debut * F / 1000, x.duree * F / 1000, x.volume);
  }
}

}  // namespace courtcircuit
