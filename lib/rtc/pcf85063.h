#pragma once
// Pilote minimal de l'horloge RTC PCF85063 (mode 24 h).
// Le bus I2C (Wire) doit déjà être démarré par l'appelant.
// L'heure stockée est l'heure locale (pas de gestion de l'heure d'été).
#include <Arduino.h>
#include <Wire.h>
#include "calculs.h"

class PCF85063 {
public:
  explicit PCF85063(uint8_t adresse, TwoWire &wire = Wire) : _adr(adresse), _wire(wire) {}

  // Lit la date. heurePerdue = true si l'oscillateur s'est arrêté depuis le dernier
  // réglage (pile absente ou vide) : l'heure n'est alors pas fiable.
  bool lire(calculs::DateHeure &d, bool &heurePerdue);
  // Règle la date et efface le drapeau « heure perdue »
  bool regler(const calculs::DateHeure &d);

private:
  uint8_t _adr;
  TwoWire &_wire;
};
