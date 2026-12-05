// Diagnostic d'UN panneau HUB75 128x64 (1/32 scan).
// Alimenter le panneau par la LRS-100-5, masse commune avec la carte.
#include <Arduino.h>
#include <ESP32-HUB75-MatrixPanel-I2S-DMA.h>

#include "board_pins.h"

#define PANEL_W 128
#define PANEL_H 64
#define PANEL_CHAIN 1  // 1 seul panneau pour ce test

MatrixPanel_I2S_DMA* ecran = nullptr;

void setup() {
  Serial.begin(115200);
  delay(1000);

  HUB75_I2S_CFG::i2s_pins pins = {HUB75_R1, HUB75_G1,  HUB75_B1, HUB75_R2, HUB75_G2,
                                  HUB75_B2, HUB75_A,   HUB75_B,  HUB75_C,  HUB75_D,
                                  HUB75_E,  HUB75_LAT, HUB75_OE, HUB75_CLK};  // ordre imposé, ne pas changer

  HUB75_I2S_CFG cfg(PANEL_W, PANEL_H, PANEL_CHAIN, pins);
  cfg.clkphase = false;                 // recommandé par Waveshare
  cfg.driver = HUB75_I2S_CFG::FM6126A;  // comme tous les exemples Waveshare
  // Si l'image reste noire ou pleine de parasites, essaie à la place :
  // cfg.driver = HUB75_I2S_CFG::SHIFTREG;
  // (autres choix : ICN2038S, FM6124, MBI5124 — voir l'exemple 04 Waveshare)

  ecran = new MatrixPanel_I2S_DMA(cfg);
  if (!ecran->begin()) {
    Serial.println("ECHEC init HUB75");
    while (true) delay(1000);
  }
  ecran->setBrightness8(255);  // ~15 % : prudent pour l'alim
  ecran->clearScreen();

  // Cadre blanc = vérifie les bords et l'absence de décalage
  ecran->drawRect(0, 0, PANEL_W, PANEL_H, ecran->color565(255, 255, 255));
  // 3 carrés R, V, B = vérifie l'ordre des couleurs
  ecran->fillRect(6, 6, 18, 18, ecran->color565(255, 0, 0));
  ecran->fillRect(28, 6, 18, 18, ecran->color565(0, 255, 0));
  ecran->fillRect(50, 6, 18, 18, ecran->color565(0, 0, 255));
  // Texte en bas = vérifie la moitié basse (ligne E)
  ecran->setTextColor(ecran->color565(255, 200, 0));
  ecran->setCursor(6, 44);
  ecran->print("Pixel LED");
}

void loop() {
  // Petit point qui défile : vérifie que tout le panneau se rafraîchit
  static int x = 1;
  ecran->drawPixel(x, 32, 0);
  x = (x + 1 < PANEL_W - 1) ? x + 1 : 1;
  ecran->drawPixel(x, 32, ecran->color565(0, 255, 255));
  delay(20);
}
