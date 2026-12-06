// Programme principal (environnement "pixel").
// Pour l'instant : démonstration du module Ecran du noyau (lib/noyau) avec un cadre,
// du texte et des balles. Port série toutes les 2 s : images/s, temps de dessin, mémoire.
// Le menu et les jeux remplaceront progressivement cette démonstration.
#include <Arduino.h>

#include "board_pins.h"
#include "calculs.h"
#include "ecran.h"

constexpr uint8_t LUMINOSITE = 200;
constexpr int NB_BALLES = 20;

noyau::Ecran ecran;

calculs::Balle balles[NB_BALLES];
uint16_t couleurBalle[NB_BALLES];
uint16_t BLANC, CYAN, JAUNE;

void afficherMemoire() {
  Serial.printf("Memoire interne libre %u o (min %u o), PSRAM libre %u o\n",
                (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
                (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.printf("=== Pixel LED : demonstration de l'ecran (%u bits, tampons en %s) ===\n",
                noyau::Ecran::COULEUR_BITS, noyau::Ecran::TAMPONS_EN_PSRAM ? "PSRAM" : "memoire interne");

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

  randomSeed(esp_random());
  for (int i = 0; i < NB_BALLES; i++) {
    calculs::Balle& b = balles[i];
    b.r = 1 + random(3);
    b.x = random(10, 118);
    b.y = random(30, 118);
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
  for (int i = 0; i < NB_BALLES; i++) {
    calculs::avancerBalle(balles[i], 1, 26, noyau::Ecran::LARGEUR - 2, noyau::Ecran::HAUTEUR - 2);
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
