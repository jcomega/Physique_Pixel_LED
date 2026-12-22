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

  // Surveillance (la puce a déjà perdu ses réglages en plein jeu, le 2026-12-19 : plus aucun son).
  // Compare les registres à leur valeur après begin() ; s'ils ont changé, écrit lesquels sur le
  // port série, réinitialise la puce et vérifie en relisant (réparation ratée : écrit aussi ce qui a échoué). ~2 ms si tout va bien.
  enum class Controle : uint8_t { INTACT, REPARE, ECHEC };  // ECHEC : puce muette ou réparation ratée
  Controle surveiller();
  // Sortie des messages de surveillance (Serial par défaut ; le programme y met son journal)
  void sortie(Print& p) { _sortie = &p; }

private:
  Print* _sortie = &Serial;
  bool ecrire(uint8_t reg, uint8_t val);
  uint8_t lire(uint8_t reg);
  bool lire(uint8_t reg, uint8_t &valeur);  // false : pas de réponse
  bool memoriser();                         // registres surveillés -> _reference

  static constexpr uint8_t SURVEILLES[] = {0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A,
                                           0x0D, 0x0E, 0x12, 0x13, 0x14, 0x1C, 0x31, 0x32, 0x37};
  static constexpr size_t NB_SURVEILLES = sizeof(SURVEILLES);
  uint8_t _reference[NB_SURVEILLES] = {};
  bool _memorise = false;
  unsigned _ecrituresRefusees = 0;  // depuis le début de la dernière réparation
  uint8_t _adr;
  TwoWire &_wire;
};
