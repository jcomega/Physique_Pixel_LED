#pragma once
// Pilote minimal de l'ADC micros ES7210 (mode esclave, MIC1 + MIC2, I2S 16 bits).
// Séquence reprise du pilote Espressif esp_codec_dev/es7210 (Apache 2.0).
// Le bus I2C (Wire) doit déjà être démarré, et MCLK/BCLK/WS fournis par l'ESP32.
// En sortie I2S stéréo : canal gauche = MIC1, canal droit = MIC2.
#include <Arduino.h>
#include <Wire.h>

class ES7210 {
public:
  explicit ES7210(uint8_t adresse, TwoWire &wire = Wire) : _adr(adresse), _wire(wire) {}

  // gainDb : 0 à 37,5 dB (par pas de 3 dB jusqu'à 33, puis 34,5 / 36 / 37,5)
  bool begin(float gainDb = 30.0f);
  bool setGain(float gainDb);

private:
  bool selectionnerMicros();
  static uint8_t codeGain(float db);
  bool ecrire(uint8_t reg, uint8_t val);
  bool modifier(uint8_t reg, uint8_t masque, uint8_t valeur);
  uint8_t lire(uint8_t reg);

  uint8_t _adr;
  TwoWire &_wire;
  uint8_t _gain = 10;  // code 10 = 30 dB
};
