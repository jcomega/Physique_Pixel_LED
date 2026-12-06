// Programme principal (environnement "pixel").
// Pour l'instant : démonstration des modules Stockage et Ecran du noyau (lib/noyau).
// Au démarrage : SD montée AVANT l'écran, petit fichier écrit puis relu, racine de la carte
// listée sur le port série. À l'écran : cadre, texte, état de la SD et balles.
// Port série toutes les 2 s : images/s, temps de dessin, mémoire.
// Le menu et les jeux remplaceront progressivement cette démonstration.
#include <Arduino.h>

#include "board_pins.h"
#include "calculs.h"
#include "ecran.h"
#include "stockage.h"

constexpr uint8_t LUMINOSITE = 200;
constexpr int NB_BALLES = 20;
const char* const FICHIER_TEST = "pixel_test.txt";  // relatif : à la racine (dossier de jeu vide)

noyau::Stockage stockage;
noyau::Ecran ecran;
char etatSD[24] = "SD ABSENTE";

calculs::Balle balles[NB_BALLES];
uint16_t couleurBalle[NB_BALLES];
uint16_t BLANC, CYAN, JAUNE, VERT, ROUGE;

void afficherMemoire() {
  Serial.printf("Memoire interne libre %u o (min %u o), PSRAM libre %u o\n",
                (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
                (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
}

void afficherEntree(const char* nom, bool estDossier, size_t taille, void*) {
  if (estDossier) {
    Serial.printf("  [dossier] %s\n", nom);
  } else {
    Serial.printf("  %-30s %u o\n", nom, (unsigned)taille);
  }
}

// Montage de la carte, écriture + relecture d'un petit fichier, liste de la racine
void testerStockage() {
  if (!stockage.monter(PIN_SD_CLK, PIN_SD_CMD, PIN_SD_D0)) {
    Serial.println("SD : absente ou illisible (le programme continue sans)");
    return;
  }
  const unsigned go = (unsigned)((stockage.tailleCarte() + 500000000ULL) / 1000000000ULL);
  Serial.printf("SD : montee, %u Go\n", go);

  const char texte[] = "Pixel LED : test du module Stockage\n";
  char lu[64] = {};
  const bool ecrit = stockage.ecrire(FICHIER_TEST, reinterpret_cast<const uint8_t*>(texte), strlen(texte));
  const size_t n = stockage.lire(FICHIER_TEST, reinterpret_cast<uint8_t*>(lu), sizeof(lu) - 1);
  const bool ok = ecrit && n == strlen(texte) && strcmp(lu, texte) == 0;
  Serial.printf("SD : ecriture + relecture de /%s : %s (taille %u o)\n", FICHIER_TEST, ok ? "OK" : "ECHEC",
                (unsigned)stockage.taille(FICHIER_TEST));
  snprintf(etatSD, sizeof(etatSD), ok ? "SD OK %u Go" : "SD ECHEC", go);

  Serial.println("SD : contenu de la racine :");
  const int nb = stockage.lister("/", afficherEntree);
  Serial.printf("SD : %d entree(s)\n", nb);
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.printf("=== Pixel LED : demonstration du noyau (ecran %u bits, tampons en %s) ===\n",
                noyau::Ecran::COULEUR_BITS, noyau::Ecran::TAMPONS_EN_PSRAM ? "PSRAM" : "memoire interne");

  testerStockage();  // la SD doit être montée AVANT l'écran

  const HUB75_I2S_CFG::i2s_pins broches = {HUB75_R1, HUB75_G1,  HUB75_B1, HUB75_R2, HUB75_G2,
                                           HUB75_B2, HUB75_A,   HUB75_B,  HUB75_C,  HUB75_D,
                                           HUB75_E,  HUB75_LAT, HUB75_OE, HUB75_CLK};  // ordre imposé
  if (!ecran.demarrer(broches, LUMINOSITE)) {
    Serial.println("ECHEC du demarrage de l'ecran");
    while (true) delay(1000);
  }
  afficherMemoire();

  auto& g = ecran.gfx();
  BLANC = g.color565(255, 255, 255);
  CYAN = g.color565(0, 255, 255);
  JAUNE = g.color565(255, 200, 0);
  VERT = g.color565(0, 255, 0);
  ROUGE = g.color565(255, 0, 0);

  randomSeed(esp_random());
  for (int i = 0; i < NB_BALLES; i++) {
    calculs::Balle& b = balles[i];
    b.r = 1 + random(3);
    b.x = random(10, 118);
    b.y = random(40, 118);
    const float angle = random(360) * PI / 180.0f;
    b.vx = 2.0f * cosf(angle);
    b.vy = 2.0f * sinf(angle);
    couleurBalle[i] = g.color565(random(64, 256), random(64, 256), random(64, 256));
  }
}

void loop() {
  static uint32_t debutMesure = 0, nbImages = 0, dureeDessin = 0;
  auto& g = ecran.gfx();

  const uint32_t t0 = micros();
  ecran.effacer();
  g.drawRect(0, 0, noyau::Ecran::LARGEUR, noyau::Ecran::HAUTEUR, BLANC);
  g.setTextSize(1);
  g.setTextColor(JAUNE);
  g.setCursor(37, 6);
  g.print("PIXEL LED");
  g.setTextColor(CYAN);
  g.setCursor(22, 16);
  g.printf("%u BITS  %s", noyau::Ecran::COULEUR_BITS, noyau::Ecran::TAMPONS_EN_PSRAM ? "PSRAM" : "INTERNE");
  g.setTextColor(strncmp(etatSD, "SD OK", 5) == 0 ? VERT : ROUGE);
  g.setCursor(4, 26);
  g.print(etatSD);
  for (int i = 0; i < NB_BALLES; i++) {
    calculs::avancerBalle(balles[i], 1, 36, noyau::Ecran::LARGEUR - 2, noyau::Ecran::HAUTEUR - 2);
    g.fillCircle(lroundf(balles[i].x), lroundf(balles[i].y), balles[i].r, couleurBalle[i]);
  }
  dureeDessin += micros() - t0;
  ecran.afficher();

  nbImages++;
  const uint32_t maintenant = millis();
  if (maintenant - debutMesure >= 2000) {
    Serial.printf("%.1f images/s, dessin %.1f ms par image | ", nbImages * 1000.0f / (maintenant - debutMesure),
                  dureeDessin / 1000.0f / nbImages);
    afficherMemoire();
    debutMesure = maintenant;
    nbImages = 0;
    dureeDessin = 0;
  }
}
