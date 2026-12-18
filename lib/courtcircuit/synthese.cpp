// Optimisé pour la vitesse sur l'ESP32 (le projet est compilé en -Os)
#if defined(ESP_PLATFORM)
#pragma GCC optimize("O2")
#endif
#include "synthese.h"

#include <cmath>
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

struct Liste {
  const Note* notes;
  int nb;
};
#define LISTE(x) {x, (int)(sizeof(x) / sizeof(x[0]))}
const Liste LISTES[] = {LISTE(DEPLACE), LISTE(TOURNE),      LISTE(POSE),   LISTE(GRILLE), LISTE(CHAINE), LISTE(ECLAIR),
                        LISTE(RESISTANCES), LISTE(CHARGE), LISTE(DEPART), LISTE(GAGNE),  LISTE(PERDU)};
#undef LISTE

// ---------- Musique : la mineur, 132 à la noire, 16 mesures de 8 croches ----------
constexpr int MESURES = 16, CROCHES = MESURES * 8;
constexpr uint32_t CROCHE = F * 60 / 132 / 2;  // échantillons
// Mélodie : notes MIDI ; 0 = silence, 1 = la note précédente continue
const uint8_t MELODIE[CROCHES] = {
    69, 0,  72, 71, 69, 0,  64, 67,  69, 1,  0,  64, 67, 69, 0,  0,   //
    65, 0,  69, 72, 0,  71, 69, 65,  67, 1,  71, 0,  74, 71, 67, 0,   //
    69, 0,  72, 71, 69, 0,  76, 74,  72, 1,  0,  67, 64, 67, 72, 0,   //
    74, 0,  77, 74, 0,  72, 69, 65,  68, 1,  71, 0,  76, 1,  0,  0,   //
    77, 76, 72, 0,  69, 72, 0,  0,   74, 72, 71, 0,  67, 71, 0,  0,   //
    76, 0,  71, 0,  79, 76, 71, 67,  72, 1,  69, 0,  64, 0,  69, 0,   //
    74, 0,  69, 74, 77, 0,  74, 0,   72, 0,  69, 72, 76, 0,  72, 0,   //
    71, 68, 64, 68, 71, 0,  74, 71,  76, 1,  1,  0,  64, 68, 71, 0};
// Accord de chaque mesure : fondamentale (basse), tierce et quinte en demi-tons
struct Accord {
  uint8_t basse, tierce, quinte;
};
const Accord ACCORDS[MESURES] = {{45, 3, 7}, {45, 3, 7}, {41, 4, 7}, {43, 4, 7}, {45, 3, 7}, {48, 4, 7},
                                 {38, 3, 7}, {40, 4, 7}, {41, 4, 7}, {43, 4, 7}, {40, 3, 7}, {45, 3, 7},
                                 {38, 3, 7}, {41, 4, 7}, {40, 4, 7}, {40, 4, 7}};

float hertz(int midi) { return 440.0f * powf(2.0f, (midi - 69) / 12.0f); }

void musique(int16_t* s, uint32_t n) {
  for (int k = 0; k < CROCHES; k++) {
    const uint32_t t = (uint32_t)k * CROCHE;
    const Accord& a = ACCORDS[k / 8];
    const int temps = k % 8;
    if (MELODIE[k] > 1) {
      int duree = 1;
      while (k + duree < CROCHES && MELODIE[k + duree] == 1) duree++;
      const float f = hertz(MELODIE[k]);
      ajouter(s, n, Onde::CARREE, f, f, t, (uint32_t)duree * CROCHE * 9 / 10, 24);
    }
    // Basse syncopée : fondamentale, octave
    static const int8_t BASSE[8] = {0, -1, 0, 12, -1, 0, 12, 7};
    if (BASSE[temps] >= 0) {
      const float f = hertz(a.basse + BASSE[temps]);
      ajouter(s, n, Onde::TRIANGLE, f, f, t, CROCHE * 9 / 10, 42);
    }
    // Arpège discret en doubles croches
    for (int d = 0; d < 2; d++) {
      const int degres[4] = {0, a.tierce, a.quinte, 12};
      const float f = hertz(a.basse + 24 + degres[(2 * k + d) % 4]);
      ajouter(s, n, Onde::FINE, f, f, t + (uint32_t)d * CROCHE / 2, CROCHE / 2, 8);
    }
    // Batterie : grosse caisse, caisse claire, charleston
    if (temps == 0 || temps == 3 || temps == 4) ajouter(s, n, Onde::TRIANGLE, 150, 45, t, F / 10, 46);
    if (temps == 2 || temps == 6) ajouter(s, n, Onde::BRUIT, 6000, 3000, t, F / 12, 18);
    ajouter(s, n, Onde::BRUIT, 15000, 15000, t + CROCHE / 2, F / 40, 7);
  }
}
}  // namespace

uint32_t tramesSon(Effet effet) {
  if (effet == Effet::MUSIQUE) return CROCHES * CROCHE;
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
  if (effet == Effet::MUSIQUE) {
    musique(s, n);
    return;
  }
  const Liste& l = LISTES[(int)effet];
  for (int k = 0; k < l.nb; k++) {
    const Note& x = l.notes[k];
    ajouter(s, n, x.onde, x.f0, x.f1, x.debut * F / 1000, x.duree * F / 1000, x.volume);
  }
}

}  // namespace courtcircuit
