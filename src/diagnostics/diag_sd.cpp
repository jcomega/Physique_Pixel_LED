// Diagnostic de la carte TF / microSD (sans panneau LED) :
// montage SD_MMC en mode 1 bit, infos carte, liste des fichiers,
// puis écriture et relecture d'un fichier test.txt.
// Appuyer sur BOOT pour relancer le test.
#include <Arduino.h>
#include <FS.h>
#include <SD_MMC.h>
#include "board_pins.h"

static const char *const FICHIER_TEST = "/test.txt";

static const char *typeCarte(uint8_t t) {
  switch (t) {
    case CARD_MMC:  return "MMC";
    case CARD_SD:   return "SD";
    case CARD_SDHC: return "SDHC";
    default:        return "inconnu";
  }
}

// Liste les fichiers d'un dossier (sans récursion)
static void lister(const char *chemin) {
  File dossier = SD_MMC.open(chemin);
  if (!dossier || !dossier.isDirectory()) {
    Serial.printf("Impossible d'ouvrir le dossier %s\n", chemin);
    return;
  }
  int n = 0;
  for (File f = dossier.openNextFile(); f; f = dossier.openNextFile()) {
    if (f.isDirectory()) Serial.printf("  [DIR]  %s\n", f.name());
    else Serial.printf("  %8u octets  %s\n", (unsigned)f.size(), f.name());
    n++;
  }
  if (n == 0) Serial.println("  (vide)");
}

static void lancerTest() {
  Serial.println("\n===== Test carte microSD =====");

  SD_MMC.setPins(PIN_SD_CLK, PIN_SD_CMD, PIN_SD_D0);
  // Mode 1 bit (second argument = true), sans formatage automatique
  if (!SD_MMC.begin("/sdcard", true, false)) {
    Serial.println("ECHEC du montage : carte absente, mal enfoncee ou non FAT32 ?");
    return;
  }
  Serial.printf("Type    : %s\n", typeCarte(SD_MMC.cardType()));
  Serial.printf("Taille  : %llu Mo\n", SD_MMC.cardSize() / (1024ULL * 1024ULL));
  Serial.printf("Total   : %llu Mo, utilise : %llu Mo\n",
                SD_MMC.totalBytes() / (1024ULL * 1024ULL),
                SD_MMC.usedBytes() / (1024ULL * 1024ULL));

  Serial.println("\nContenu de la racine :");
  lister("/");

  Serial.printf("\nEcriture de %s ...\n", FICHIER_TEST);
  File f = SD_MMC.open(FICHIER_TEST, FILE_WRITE);
  if (!f) {
    Serial.println("ECHEC : ouverture en ecriture");
  } else {
    f.printf("Bonjour depuis Pixel LED ! millis = %lu\n", (unsigned long)millis());
    f.close();
    Serial.println("OK");
  }

  Serial.printf("Relecture de %s :\n", FICHIER_TEST);
  f = SD_MMC.open(FICHIER_TEST, FILE_READ);
  if (!f) {
    Serial.println("ECHEC : ouverture en lecture");
  } else {
    while (f.available()) Serial.write(f.read());
    f.close();
  }

  SD_MMC.end();
  Serial.println("===== Fin du test (BOOT = recommencer) =====");
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_BTN_BOOT, INPUT_PULLUP);
  delay(2000);  // laisse le temps d'ouvrir le moniteur série
  lancerTest();
}

void loop() {
  if (digitalRead(PIN_BTN_BOOT) == LOW) {
    delay(50);
    while (digitalRead(PIN_BTN_BOOT) == LOW) delay(10);
    lancerTest();
  }
  delay(20);
}
