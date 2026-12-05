// Diagnostic audio (sans panneau LED) :
//  1. mesure le bruit des 2 micros au repos (ES7210)
//  2. joue 3 bips dans le haut-parleur (ES8311 + ampli) en écoutant les micros
//     -> si le niveau monte pendant les bips, toute la chaîne audio fonctionne
//  3. affiche ensuite un vu-mètre des micros ; BOOT = rejouer les bips
// Brancher un petit haut-parleur sur le connecteur HP de la carte.
#include <Arduino.h>
#include <Wire.h>
#include <ESP_I2S.h>
#include "board_pins.h"
#include "calculs.h"
#include "es7210.h"
#include "es8311.h"

constexpr uint32_t FREQ_ECH   = 48000;  // Hz (MCLK = 256 x 48 kHz = 12,288 MHz)
constexpr size_t   TRAMES     = 480;    // 10 ms par bloc
constexpr uint8_t  VOLUME_HP  = 70;     // volume du codec, 0..100
constexpr float    AMPLITUDE  = 0.25f;  // amplitude des bips (fraction de la pleine échelle)
constexpr float    GAIN_MICRO = 30.0f;  // dB

I2SClass i2s;
ES8311 codecHp(ADDR_ES8311);
ES7210 codecMicros(ADDR_ES7210);

// Tampons stéréo statiques (G = MIC1, D = MIC2) : aucune allocation pendant l'exécution
static int16_t tamponLu[TRAMES * 2];
static int16_t tamponBip[TRAMES * 2];

// Lit un bloc de 10 ms et renvoie le niveau de chaque micro en dBFS
static bool lireNiveaux(float &db1, float &db2) {
  const size_t lu = i2s.readBytes((char *)tamponLu, sizeof(tamponLu));
  if (lu != sizeof(tamponLu)) return false;
  db1 = calculs::enDbfs(calculs::rmsCanal(tamponLu, TRAMES, 2, 0));
  db2 = calculs::enDbfs(calculs::rmsCanal(tamponLu, TRAMES, 2, 1));
  return true;
}

// Mesure le niveau moyen (en dBFS) pendant nbBlocs x 10 ms
static void mesurer(int nbBlocs, float &moy1, float &moy2) {
  float s1 = 0, s2 = 0;
  int n = 0;
  for (int i = 0; i < nbBlocs; i++) {
    float a, b;
    if (lireNiveaux(a, b)) { s1 += a; s2 += b; n++; }
  }
  moy1 = n ? s1 / n : calculs::DBFS_MIN;
  moy2 = n ? s2 / n : calculs::DBFS_MIN;
}

// Joue un bip et mesure en même temps le niveau des micros
static void bip(float freqHz, int dureeMs, float &moy1, float &moy2) {
  const int nbBlocs = dureeMs / 10;
  const int rampe = FREQ_ECH / 200;  // 5 ms de fondu pour éviter les « clics »
  const int total = nbBlocs * TRAMES;
  float phase = 0;
  const float pas = 2.0f * PI * freqHz / FREQ_ECH;
  float s1 = 0, s2 = 0;
  int n = 0;

  for (int b = 0; b < nbBlocs; b++) {
    for (size_t i = 0; i < TRAMES; i++) {
      const int k = b * TRAMES + i;
      float env = 1.0f;
      if (k < rampe) env = (float)k / rampe;
      else if (k > total - rampe) env = (float)(total - k) / rampe;
      const int16_t v = (int16_t)(sinf(phase) * AMPLITUDE * env * 32767.0f);
      tamponBip[2 * i] = v;      // gauche
      tamponBip[2 * i + 1] = v;  // droite
      phase += pas;
      if (phase > 2.0f * PI) phase -= 2.0f * PI;
    }
    i2s.write((const uint8_t *)tamponBip, sizeof(tamponBip));
    float a, c;
    if (b >= 3 && lireNiveaux(a, c)) { s1 += a; s2 += c; n++; }  // ignore le début
  }
  moy1 = n ? s1 / n : calculs::DBFS_MIN;
  moy2 = n ? s2 / n : calculs::DBFS_MIN;
}

static void testBoucle() {
  Serial.println("\n--- Bruit au repos (micros) ---");
  float r1, r2;
  mesurer(10, r1, r2);  // vide les tampons
  mesurer(50, r1, r2);  // 0,5 s de mesure
  Serial.printf("MIC1 %6.1f dBFS   MIC2 %6.1f dBFS\n", r1, r2);

  Serial.println("\n--- 3 bips dans le haut-parleur ---");
  digitalWrite(PIN_PA_EN, HIGH);  // ampli allumé
  delay(50);
  const float freqs[3] = {440.0f, 880.0f, 1320.0f};
  float max1 = calculs::DBFS_MIN, max2 = calculs::DBFS_MIN;
  for (float f : freqs) {
    float b1, b2;
    bip(f, 400, b1, b2);
    Serial.printf("Bip %4.0f Hz : MIC1 %6.1f dBFS   MIC2 %6.1f dBFS\n", f, b1, b2);
    if (b1 > max1) max1 = b1;
    if (b2 > max2) max2 = b2;
    mesurer(15, b1, b2);  // 150 ms de pause
  }
  digitalWrite(PIN_PA_EN, LOW);   // ampli coupé : pas de souffle au repos

  // Verdict : le son du HP doit faire monter le niveau d'au moins 10 dB
  const bool ok1 = max1 - r1 >= 10.0f;
  const bool ok2 = max2 - r2 >= 10.0f;
  Serial.printf("\nMIC1 : %s (+%.1f dB)   MIC2 : %s (+%.1f dB)\n",
                ok1 ? "OK" : "PAS DE SIGNAL", max1 - r1, ok2 ? "OK" : "PAS DE SIGNAL", max2 - r2);
  if (!ok1 && !ok2)
    Serial.println("Aucun micro n'entend le HP : bips audibles ? -> micros en cause, sinon HP/ampli.");
  Serial.println("\n--- Vu-metre (parle ou tape dans les mains) ; BOOT = rejouer les bips ---");
}

// Barre de 30 caractères entre -80 et -10 dBFS
static void barre(char *dst, float db) {
  int n = (int)((db + 80.0f) * 30.0f / 70.0f);
  n = n < 0 ? 0 : (n > 30 ? 30 : n);
  for (int i = 0; i < 30; i++) dst[i] = i < n ? '#' : '.';
  dst[30] = '\0';
}

void setup() {
  Serial.begin(115200);
  delay(1500);
  Serial.println("=== Diagnostic audio ESP32-S3-RGB-Matrix ===");

  pinMode(PIN_BTN_BOOT, INPUT_PULLUP);
  pinMode(PIN_PA_EN, OUTPUT);
  digitalWrite(PIN_PA_EN, LOW);

  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, 400000);

  // I2S d'abord : les codecs ont besoin de MCLK pour fonctionner
  i2s.setPins(PIN_I2S_BCLK, PIN_I2S_WS, PIN_I2S_DOUT, PIN_I2S_DIN, PIN_I2S_MCLK);
  if (!i2s.begin(I2S_MODE_STD, FREQ_ECH, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO)) {
    Serial.println("I2S   : ECHEC");
    while (true) delay(1000);
  }
  Serial.println("I2S   : OK (48 kHz, 16 bits, stereo)");

  const bool hpOk = codecHp.begin() && codecHp.setVolume(VOLUME_HP);
  Serial.printf("ES8311 (haut-parleur) : %s\n", hpOk ? "OK" : "ECHEC");
  const bool micOk = codecMicros.begin(GAIN_MICRO);
  Serial.printf("ES7210 (micros)       : %s\n", micOk ? "OK" : "ECHEC");
  if (!hpOk || !micOk) Serial.println("Verifier le scan I2C avec diag_capteurs (0x18 et 0x40).");

  delay(100);  // laisse les micros se stabiliser
  testBoucle();
}

void loop() {
  // Vu-mètre : moyenne sur 100 ms
  float a, b;
  mesurer(10, a, b);
  char b1[31], b2[31];
  barre(b1, a);
  barre(b2, b);
  Serial.printf("MIC1 %6.1f %s   MIC2 %6.1f %s\n", a, b1, b, b2);

  if (digitalRead(PIN_BTN_BOOT) == LOW) {
    while (digitalRead(PIN_BTN_BOOT) == LOW) delay(10);  // attend le relâchement
    testBoucle();
  }
}
