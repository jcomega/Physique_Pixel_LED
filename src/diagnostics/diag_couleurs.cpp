// Diagnostic des couleurs : dégradés fixes pour comparer la profondeur de couleur 6 et 8 bits,
// avec les tampons de l'écran en PSRAM (environnement diag_couleurs, -DSPIRAM_DMA_BUFFER)
// ou en mémoire interne (diag_couleurs_interne). Au démarrage, mesure du temps de dessin
// d'un écran complet, affichée sur le port série.
// De haut en bas :
//   - texte « 6 BITS » ou « 8 BITS »
//   - arc-en-ciel horizontal à pleine intensité
//   - le même arc-en-ciel qui s'assombrit jusqu'au noir (là où les marches se voient le plus)
//   - rampes du noir au maximum : gris, rouge, vert, bleu
// Les couleurs sont tracées en 8 bits par composante (drawPixelRGB888) : c'est la profondeur
// de l'écran qui limite, pas le format RGB565.
// BOOT : bascule 6 <-> 8 bits. La profondeur se choisit au démarrage de l'écran, donc le choix
// est mémorisé (NVS) et la carte redémarre.
#include <Arduino.h>
#include <ESP32-HUB75-MatrixPanel-I2S-DMA.h>
#include <Preferences.h>

#include <ESP32-HUB75-VirtualMatrixPanel_T.hpp>

#include "board_pins.h"

constexpr uint16_t PANNEAU_L = 128;
constexpr uint16_t PANNEAU_H = 64;
constexpr uint16_t RANGEES = 2;
constexpr uint16_t COLONNES = 1;
constexpr uint8_t LUMINOSITE = 200;

using Ecran = VirtualMatrixPanel_T<CHAIN_BOTTOM_RIGHT_UP_ZZ>;
MatrixPanel_I2S_DMA* dma = nullptr;
Ecran* ecran = nullptr;
Preferences preferences;
uint8_t bits = 8;

// Emplacement des tampons de l'écran, selon l'environnement compilé
#if defined(SPIRAM_DMA_BUFFER)
const char* const MODE_TAMPONS = "PSRAM";    // diag_couleurs
#else
const char* const MODE_TAMPONS = "INTERNE";  // diag_couleurs_interne
#endif

// Teinte t de 0 à 1535 (6 secteurs de 256) -> couleur pleine intensité
void teinte(int t, uint8_t& r, uint8_t& g, uint8_t& b) {
  const int s = t / 256, f = t % 256;
  switch (s) {
    case 0:
      r = 255;
      g = f;
      b = 0;
      break;  // rouge -> jaune
    case 1:
      r = 255 - f;
      g = 255;
      b = 0;
      break;  // jaune -> vert
    case 2:
      r = 0;
      g = 255;
      b = f;
      break;  // vert -> cyan
    case 3:
      r = 0;
      g = 255 - f;
      b = 255;
      break;  // cyan -> bleu
    case 4:
      r = f;
      g = 0;
      b = 255;
      break;  // bleu -> magenta
    default:
      r = 255;
      g = 0;
      b = 255 - f;
      break;  // magenta -> rouge
  }
}

void dessiner() {
  dma->clearScreen();
  const int L = 128;

  // Texte en haut
  ecran->setTextSize(1);
  ecran->setTextColor(ecran->color565(255, 255, 255));
  ecran->setCursor(2, 1);
  ecran->printf("%u BITS  %s", bits, MODE_TAMPONS);

  // Arc-en-ciel pleine intensité : lignes 10 à 41
  for (int x = 0; x < L; x++) {
    uint8_t r, g, b;
    teinte(x * 1536 / L, r, g, b);
    for (int y = 10; y < 42; y++) ecran->drawPixelRGB888(x, y, r, g, b);
  }

  // Arc-en-ciel qui s'assombrit jusqu'au noir : lignes 42 à 89
  for (int x = 0; x < L; x++) {
    uint8_t r, g, b;
    teinte(x * 1536 / L, r, g, b);
    for (int y = 42; y < 90; y++) {
      const int k = 255 - (y - 42) * 255 / 47;  // 255 -> 0
      ecran->drawPixelRGB888(x, y, r * k / 255, g * k / 255, b * k / 255);
    }
  }

  // Rampes du noir au maximum : gris, rouge, vert, bleu (9 lignes chacune, 1 ligne d'écart)
  for (int x = 0; x < L; x++) {
    const uint8_t v = x * 255 / (L - 1);
    for (int i = 0; i < 9; i++) {
      ecran->drawPixelRGB888(x, 90 + i, v, v, v);
      ecran->drawPixelRGB888(x, 100 + i, v, 0, 0);
      ecran->drawPixelRGB888(x, 110 + i, 0, v, 0);
      ecran->drawPixelRGB888(x, 120 + i - (i == 8 ? 1 : 0), 0, 0, v);  // dernière ligne = 127
    }
  }
}

// Temps moyen d'une opération de dessin (dans le tampon caché, sur N essais)
template <typename Fonction>
float chronometrer(const char* nom, Fonction f) {
  constexpr int N = 5;
  const int64_t t0 = esp_timer_get_time();
  for (int i = 0; i < N; i++) f();
  const float ms = (esp_timer_get_time() - t0) / 1000.0f / N;
  Serial.printf("  %-40s : %7.2f ms\n", nom, ms);
  delay(20);  // laisse passer la ligne sur l'USB série
  return ms;
}

// Mesure du temps de dessin d'un écran complet de 128 x 128 pixels
void mesurerDessin() {
  Serial.printf("--- Temps de dessin : tampons %s, %u bits ---\n", MODE_TAMPONS, bits);
  const uint16_t bleu = ecran->color565(40, 80, 200);
  chronometrer("effacer l'ecran (clearScreen)", [] { dma->clearScreen(); });
  chronometrer("remplir l'ecran (fillScreen)", [&] { ecran->fillScreen(bleu); });
  chronometrer("rectangle 128x128 (fillRect)", [&] { ecran->fillRect(0, 0, 128, 128, bleu); });
  const float pixels = chronometrer("16384 pixels un par un (drawPixel)", [] {
    for (int y = 0; y < 128; y++) {
      for (int x = 0; x < 128; x++) ecran->drawPixel(x, y, ecran->color565(x * 2, y * 2, 128));
    }
  });
  const float image = chronometrer("image de degrades complete (RGB888)", [] { dessiner(); });
  chronometrer("une case 15x15 (fillRect)", [&] { ecran->fillRect(16, 16, 15, 15, bleu); });
  delay(20);
  Serial.printf("  => %.2f us par pixel ; image complete redessinee a chaque fois : %.0f images/s au plus\n",
                pixels * 1000.0f / 16384, 1000.0f / image);
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  pinMode(PIN_BTN_BOOT, INPUT_PULLUP);

  preferences.begin("couleurs", false);
  bits = preferences.getUChar("bits", 8);
  if (bits != 6 && bits != 8) bits = 8;
  Serial.printf("=== Diagnostic couleurs : %u bits, tampons en %s ===\n", bits, MODE_TAMPONS);

  HUB75_I2S_CFG::i2s_pins pins = {HUB75_R1, HUB75_G1,  HUB75_B1, HUB75_R2, HUB75_G2,
                                  HUB75_B2, HUB75_A,   HUB75_B,  HUB75_C,  HUB75_D,
                                  HUB75_E,  HUB75_LAT, HUB75_OE, HUB75_CLK};  // ordre imposé
  auto cfg = Ecran::makeDMAConfig(PANNEAU_L, PANNEAU_H, RANGEES, COLONNES, pins);
  cfg.clkphase = false;
  cfg.driver = HUB75_I2S_CFG::FM6126A;
  cfg.double_buff = true;
  cfg.min_refresh_rate = 120;
  cfg.setPixelColorDepthBits(bits);
  dma = new MatrixPanel_I2S_DMA(cfg);
  if (!dma->begin()) {
    Serial.println("ECHEC init HUB75");
    while (true) delay(1000);
  }
  dma->setBrightness8(LUMINOSITE);
  ecran = new Ecran(*dma, cfg);

  mesurerDessin();  // dans le tampon caché, l'image est redessinée juste après

  // Image fixe : dessinée dans les deux tampons
  for (int i = 0; i < 2; i++) {
    dessiner();
    dma->flipDMABuffer();
  }
  Serial.println("BOOT : basculer entre 6 et 8 bits (la carte redemarre)");
}

void loop() {
  if (digitalRead(PIN_BTN_BOOT) == LOW) {
    while (digitalRead(PIN_BTN_BOOT) == LOW) delay(10);
    bits = (bits == 8) ? 6 : 8;
    preferences.putUChar("bits", bits);
    Serial.printf("Passage en %u bits : redemarrage\n", bits);
    delay(100);
    ESP.restart();
  }
  delay(20);
}
