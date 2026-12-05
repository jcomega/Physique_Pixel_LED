// Pilote minimal ES7210 — reprend es7210_open(), es7210_mic_select(),
// es7210_set_bits() et es7210_start() du pilote Espressif esp_codec_dev
// (SPDX-License-Identifier: Apache-2.0), pour MIC1 + MIC2 en mode esclave.
#include "es7210.h"

bool ES7210::begin(float gainDb) {
  _wire.beginTransmission(_adr);
  if (_wire.endTransmission() != 0) return false;  // puce absente
  _gain = codeGain(gainDb);

  bool ok = true;
  // --- Ouverture (es7210_open) ---
  ok &= ecrire(0x00, 0xFF);  // réinitialisation
  ok &= ecrire(0x00, 0x41);
  ok &= ecrire(0x01, 0x3F);  // horloges coupées pendant la configuration
  ok &= ecrire(0x09, 0x30);  // durée d'initialisation de la puce
  ok &= ecrire(0x0A, 0x30);  // durée de mise sous tension
  ok &= ecrire(0x23, 0x2A);  // filtres passe-haut ADC1/2
  ok &= ecrire(0x22, 0x0A);
  ok &= ecrire(0x20, 0x0A);  // filtres passe-haut ADC3/4
  ok &= ecrire(0x21, 0x2A);
  ok &= modifier(0x08, 0x01, 0x00);  // mode esclave
  ok &= ecrire(0x40, 0x43);  // analogique : VDDA 3,3 V, VMID 5 kΩ
  ok &= ecrire(0x41, 0x70);  // polarisation MIC1/2 : 2,87 V
  ok &= ecrire(0x42, 0x70);  // polarisation MIC3/4 : 2,87 V
  ok &= ecrire(0x07, 0x20);  // suréchantillonnage
  ok &= ecrire(0x02, 0xC1);  // diviseur d'horloge (MCLK = 256 x fs)
  ok &= selectionnerMicros();
  const uint8_t regHorloges = lire(0x01);  // valeur à restaurer au démarrage

  // --- Format (es7210_set_bits + config_fmt) : I2S standard 16 bits ---
  ok &= ecrire(0x11, (lire(0x11) & 0x1C) | 0x60);

  // --- Démarrage (es7210_start) ---
  ok &= ecrire(0x01, regHorloges);
  ok &= ecrire(0x06, 0x00);  // tout sous tension
  ok &= ecrire(0x40, 0x43);
  ok &= ecrire(0x47, 0x08);  // alimentation MIC1..4
  ok &= ecrire(0x48, 0x08);
  ok &= ecrire(0x49, 0x08);
  ok &= ecrire(0x4A, 0x08);
  ok &= selectionnerMicros();
  ok &= ecrire(0x40, 0x43);
  ok &= ecrire(0x00, 0x71);
  ok &= ecrire(0x00, 0x41);
  return ok;
}

bool ES7210::setGain(float gainDb) {
  _gain = codeGain(gainDb);
  return modifier(0x43, 0x0F, _gain) && modifier(0x44, 0x0F, _gain);
}

// Active MIC1 et MIC2, coupe MIC3/MIC4, sans TDM (es7210_mic_select)
bool ES7210::selectionnerMicros() {
  bool ok = true;
  for (uint8_t i = 0; i < 4; i++) ok &= modifier(0x43 + i, 0x10, 0x00);
  ok &= ecrire(0x4B, 0xFF);  // MIC1/2 éteints
  ok &= ecrire(0x4C, 0xFF);  // MIC3/4 éteints
  ok &= modifier(0x01, 0x0B, 0x00);  // horloges ADC1/2
  ok &= ecrire(0x4B, 0x00);  // MIC1/2 allumés
  ok &= modifier(0x43, 0x1F, 0x10 | _gain);  // MIC1 : PGA actif + gain
  ok &= modifier(0x44, 0x1F, 0x10 | _gain);  // MIC2 : PGA actif + gain
  ok &= ecrire(0x12, 0x00);  // 2 micros : pas de TDM
  return ok;
}

// Même table que get_db() du pilote Espressif
uint8_t ES7210::codeGain(float db) {
  db += 0.5f;
  if (db < 33) return db < 3 ? 0 : (uint8_t)(db / 3);
  if (db < 34.5f) return 10;
  if (db < 36) return 12;
  if (db < 37) return 13;
  return 14;
}

bool ES7210::ecrire(uint8_t reg, uint8_t val) {
  _wire.beginTransmission(_adr);
  _wire.write(reg);
  _wire.write(val);
  return _wire.endTransmission() == 0;
}

bool ES7210::modifier(uint8_t reg, uint8_t masque, uint8_t valeur) {
  return ecrire(reg, (lire(reg) & ~masque) | (valeur & masque));
}

uint8_t ES7210::lire(uint8_t reg) {
  _wire.beginTransmission(_adr);
  _wire.write(reg);
  if (_wire.endTransmission(false) != 0) return 0;
  if (_wire.requestFrom(_adr, (uint8_t)1) != 1) return 0;
  return _wire.read();
}
