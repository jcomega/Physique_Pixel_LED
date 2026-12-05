// Pilote minimal PCF85063 — registres d'après la fiche technique NXP :
// 0x00 Control_1 (bit 5 STOP, bit 1 = 12/24 h), 0x04..0x0A secondes..années en BCD.
#include "pcf85063.h"

using calculs::bcd2dec;
using calculs::dec2bcd;

bool PCF85063::lire(calculs::DateHeure &d, bool &heurePerdue) {
  _wire.beginTransmission(_adr);
  _wire.write(0x04);  // registre des secondes
  if (_wire.endTransmission(false) != 0) return false;
  if (_wire.requestFrom(_adr, (uint8_t)7) != 7) return false;
  const uint8_t s = _wire.read();
  heurePerdue = s & 0x80;  // drapeau OS : oscillateur arrêté
  d.seconde = bcd2dec(s & 0x7F);
  d.minute = bcd2dec(_wire.read() & 0x7F);
  d.heure = bcd2dec(_wire.read() & 0x3F);
  d.jour = bcd2dec(_wire.read() & 0x3F);
  _wire.read();  // jour de la semaine (recalculé si besoin)
  d.mois = bcd2dec(_wire.read() & 0x1F);
  d.annee = 2000 + bcd2dec(_wire.read());
  return true;
}

bool PCF85063::regler(const calculs::DateHeure &d) {
  if (!calculs::dateValide(d)) return false;

  // Control_1 actuel (on garde les autres bits, ex. CAP_SEL = condensateur du quartz)
  _wire.beginTransmission(_adr);
  _wire.write(0x00);
  if (_wire.endTransmission(false) != 0) return false;
  if (_wire.requestFrom(_adr, (uint8_t)1) != 1) return false;
  const uint8_t ctrl1 = _wire.read() & ~0x22;  // 24 h (bit 1 = 0), STOP effacé

  // STOP = 1 pendant le réglage
  _wire.beginTransmission(_adr);
  _wire.write(0x00);
  _wire.write(ctrl1 | 0x20);
  if (_wire.endTransmission() != 0) return false;

  // Écriture des 7 registres d'un coup (efface aussi le drapeau OS)
  _wire.beginTransmission(_adr);
  _wire.write(0x04);
  _wire.write(dec2bcd(d.seconde));
  _wire.write(dec2bcd(d.minute));
  _wire.write(dec2bcd(d.heure));
  _wire.write(dec2bcd(d.jour));
  _wire.write(calculs::jourSemaine(d.annee, d.mois, d.jour));
  _wire.write(dec2bcd(d.mois));
  _wire.write(dec2bcd(d.annee - 2000));
  if (_wire.endTransmission() != 0) return false;

  // Redémarrage de l'horloge (STOP = 0) : elle repart pile à la seconde écrite
  _wire.beginTransmission(_adr);
  _wire.write(0x00);
  _wire.write(ctrl1);
  return _wire.endTransmission() == 0;
}
