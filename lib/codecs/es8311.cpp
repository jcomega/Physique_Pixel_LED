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
  ok &= ecrire(0x31, 0x00);  // son non coupé : la réinitialisation ne remet pas ce registre à zéro
  if (ok && !_memorise) _memorise = memoriser();  // une seule fois : la référence reste celle du départ
  return ok;
}

bool ES8311::setVolume(uint8_t volume) {
  if (volume > 100) volume = 100;
  const uint8_t reg = volume == 0 ? 0 : (volume * 256) / 100 - 1;
  if (!ecrire(0x32, reg)) return false;
  for (size_t i = 0; i < NB_SURVEILLES; i++)
    if (SURVEILLES[i] == 0x32) _reference[i] = reg;
  return true;
}

bool ES8311::memoriser() {
  for (size_t i = 0; i < NB_SURVEILLES; i++)
    if (!lire(SURVEILLES[i], _reference[i])) return false;
  return true;
}

ES8311::Controle ES8311::surveiller() {
  if (!_memorise) return Controle::INTACT;  // rien à comparer
  uint8_t lues[NB_SURVEILLES];
  size_t changes = 0;
  for (size_t i = 0; i < NB_SURVEILLES; i++) {
    if (!lire(SURVEILLES[i], lues[i])) return Controle::ECHEC;
    if (lues[i] == _reference[i]) continue;
    // Relu une fois : une erreur de lecture sur le bus n'est pas un réglage perdu
    if (!lire(SURVEILLES[i], lues[i])) return Controle::ECHEC;
    if (lues[i] != _reference[i]) changes++;
  }
  if (changes == 0) return Controle::INTACT;
  _sortie->printf("ES8311 : %u reglage(s) perdu(s) sur %u :", (unsigned)changes, (unsigned)NB_SURVEILLES);
  for (size_t i = 0; i < NB_SURVEILLES; i++)
    if (lues[i] != _reference[i]) _sortie->printf(" %02x:%02x->%02x", SURVEILLES[i], _reference[i], lues[i]);
  _sortie->println();
  _ecrituresRefusees = 0;
  begin();
  const unsigned refusees = _ecrituresRefusees;
  // Le reste (volume, registres que begin() n'écrit pas), puis relecture : réparé pour de vrai ?
  bool repare = refusees == 0;
  for (size_t i = 0; i < NB_SURVEILLES; i++) {
    uint8_t valeur = 0;
    bool repond = lire(SURVEILLES[i], valeur);
    if (repond && valeur == _reference[i]) continue;
    const bool ecrit = ecrire(SURVEILLES[i], _reference[i]);
    repond = lire(SURVEILLES[i], valeur);
    if (ecrit && repond && valeur == _reference[i]) continue;
    repare = false;
    _sortie->printf("ES8311 : reparation ratee %02x:%02x->%02x%s%s\n", SURVEILLES[i], _reference[i], valeur,
                    ecrit ? "" : ", ecriture refusee", repond ? "" : ", lecture sans reponse");
  }
  if (repare) return Controle::REPARE;
  // Identité de la puce, toujours 83 11 : autre chose = ce sont les lectures qui sont fausses, pas les réglages
  uint8_t id1 = 0, id2 = 0;
  const bool lue = lire(0xFD, id1) && lire(0xFE, id2);
  _sortie->printf("ES8311 : %u ecriture(s) refusee(s), identite %02x %02x (attendu 83 11)%s\n", refusees, id1, id2,
                  lue ? "" : ", sans reponse");
  return Controle::ECHEC;
}

bool ES8311::ecrire(uint8_t reg, uint8_t val) {
  _wire.beginTransmission(_adr);
  _wire.write(reg);
  _wire.write(val);
  const bool ok = _wire.endTransmission() == 0;
  if (!ok) _ecrituresRefusees++;
  return ok;
}

uint8_t ES8311::lire(uint8_t reg) {
  uint8_t valeur = 0;
  return lire(reg, valeur) ? valeur : 0;
}

bool ES8311::lire(uint8_t reg, uint8_t &valeur) {
  _wire.beginTransmission(_adr);
  _wire.write(reg);
  if (_wire.endTransmission(false) != 0) return false;
  if (_wire.requestFrom(_adr, (uint8_t)1) != 1) return false;
  valeur = _wire.read();
  return true;
}
