#pragma once
// Pilote minimal du codec haut-parleur ES8311 (mode esclave, I2S 16 bits, 48 kHz).
// Adapté de l'exemple 09_Music_Player de Waveshare (licence Apache 2.0).
// Le bus I2C (Wire) doit déjà être démarré par l'appelant.
#include <Arduino.h>
#include <Wire.h>

class ES8311 {
public:
  explicit ES8311(uint8_t adresse, TwoWire &wire = Wire) : _adr(adresse), _wire(wire) {}

  // Initialise la puce pour 48 kHz / 16 bits (MCLK = 256 x 48 kHz fourni par l'ESP32)
  bool begin();
  // Volume numérique 0..100
  bool setVolume(uint8_t volume);

private:
  bool ecrire(uint8_t reg, uint8_t val);
  uint8_t lire(uint8_t reg);
  uint8_t _adr;
  TwoWire &_wire;
};
