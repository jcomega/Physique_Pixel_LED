// Environnement "pixel" : pour l'instant, simple test flash / PSRAM.
// Le vrai programme du jeu remplacera ce fichier.
#include <Arduino.h>

void setup() {
  Serial.begin(115200);
  delay(1500);
  Serial.printf("Flash : %u Mo\n", ESP.getFlashChipSize() / (1024 * 1024));
  Serial.printf("PSRAM : %u Mo (libre : %u Ko)\n",
                ESP.getPsramSize() / (1024 * 1024), ESP.getFreePsram() / 1024);
  Serial.printf("CPU   : %u MHz\n", getCpuFrequencyMhz());
}

void loop() {
  Serial.println("Hello Pixel LED !");
  delay(1000);
}
