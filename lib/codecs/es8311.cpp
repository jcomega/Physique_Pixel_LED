// Pilote minimal ES8311 — séquence reprise de l'exemple Waveshare 09_Music_Player
// (Apache 2.0), réduite au cas 48 kHz / MCLK 12,288 MHz / 16 bits.
#include "es8311.h"

bool ES8311::begin() {
  _wire.beginTransmission(_adr);
  if (_wire.endTransmission() != 0) return false;  // puce absente

  bool ok = true;
  // Réinitialisation puis démarrage
  ok &= ecrire(0x00, 0x1F);
  delay(20);
  ok &= ecrire(0x00, 0x00);
  ok &= ecrire(0x00, 0x80);  // mode esclave, mise en marche
  ok &= ecrire(0x01, 0x3F);  // horloges internes activées, MCLK depuis la broche MCLK

  uint8_t r = lire(0x06);
  ok &= ecrire(0x06, r & ~(1U << 5));  // SCLK non inversé

  // Horloges pour MCLK = 256 x fs (coefficients 12,288 MHz / 48 kHz)
  r = lire(0x02);
  ok &= ecrire(0x02, r);          // pre_div = 1, pre_multi = x1
  ok &= ecrire(0x03, 0x10);       // fs_mode simple vitesse, ADC OSR
  ok &= ecrire(0x04, 0x10);       // DAC OSR
  ok &= ecrire(0x05, 0x00);       // adc_div = dac_div = 1
  r = lire(0x06);
  ok &= ecrire(0x06, (r & 0xE0) | 0x03);  // bclk_div = 4
  r = lire(0x07);
  ok &= ecrire(0x07, (r & 0xC0) | 0x00);  // LRCK haut
  ok &= ecrire(0x08, 0xFF);               // LRCK bas : 256 MCLK par trame

  // Format I2S 16 bits en entrée (DAC) et en sortie (ADC)
  ok &= ecrire(0x09, lire(0x09) | (3 << 2));
  ok &= ecrire(0x0A, lire(0x0A) | (3 << 2));

  // Mise sous tension de la partie analogique et du DAC
  ok &= ecrire(0x0D, 0x01);
  ok &= ecrire(0x0E, 0x02);
  ok &= ecrire(0x12, 0x00);  // DAC alimenté
  ok &= ecrire(0x13, 0x10);  // sortie casque/HP activée
  ok &= ecrire(0x1C, 0x6A);  // égaliseur ADC contourné
  ok &= ecrire(0x37, 0x08);  // rampe du DAC
  return ok;
}

bool ES8311::setVolume(uint8_t volume) {
  if (volume > 100) volume = 100;
  const uint8_t reg = volume == 0 ? 0 : (volume * 256) / 100 - 1;
  return ecrire(0x32, reg);
}

bool ES8311::ecrire(uint8_t reg, uint8_t val) {
  _wire.beginTransmission(_adr);
  _wire.write(reg);
  _wire.write(val);
  return _wire.endTransmission() == 0;
}

uint8_t ES8311::lire(uint8_t reg) {
  _wire.beginTransmission(_adr);
  _wire.write(reg);
  if (_wire.endTransmission(false) != 0) return 0;
  if (_wire.requestFrom(_adr, (uint8_t)1) != 1) return 0;
  return _wire.read();
}
