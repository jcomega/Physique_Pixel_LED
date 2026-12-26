// Diagnostic de l'écran complet 128x128 : 2 panneaux 128x64 (1/32 scan) chaînés.
// Montage : panneau 1 (relié à la carte) en BAS, panneau 2 au-dessus,
// dans le même sens (retourné à 180° jusqu'au 2026-12-26) -> CHAIN_BOTTOM_RIGHT_UP_ZZ.
// Mire fixe + plein de balles qui rebondissent sur les bords (double tampon,
// images par seconde affichées sur le port série).
// Test de la carte microSD PENDANT l'affichage : montée avant l'écran (méthode des
// exemples Waveshare), puis un fichier est écrit et relu toutes les 2 s ; le résultat
// est affiché à l'écran (« SD OK n ») et sur le port série.
// Bouton BOOT : essaie le type de chaînage suivant (nom affiché à l'écran et en série).
// Alimenter les panneaux par la LRS-100-5, masse commune avec la carte.
#include <Arduino.h>
#include <ESP32-HUB75-MatrixPanel-I2S-DMA.h>
#include <FS.h>
#include <SD_MMC.h>

#include <ESP32-HUB75-VirtualMatrixPanel_T.hpp>

#include "board_pins.h"
#include "calculs.h"

constexpr uint16_t PANNEAU_L = 128;  // largeur d'un panneau
constexpr uint16_t PANNEAU_H = 64;   // hauteur d'un panneau
constexpr uint16_t RANGEES = 2;      // panneaux empilés verticalement
constexpr uint16_t COLONNES = 1;
constexpr uint8_t LUMINOSITE = 128;  // 128/255 = ~50 % : surveiller l'alim si l'image devient très blanche
constexpr int NB_BALLES = 40;

// Carte microSD
constexpr bool SD_APRES_ECRAN = false;  // false : montée avant l'écran (comme Waveshare) ; true : après
constexpr uint32_t PERIODE_SD_MS = 2000;
const char* const FICHIER_SD = "/ecran.txt";

using Ecran = VirtualMatrixPanel_T<CHAIN_RUNTIME>;  // chaînage modifiable à l'exécution

MatrixPanel_I2S_DMA* dma = nullptr;
Ecran* ecran = nullptr;

// Types de chaînage essayés avec BOOT (le premier = celui du montage)
struct Chainage {
  PANEL_CHAIN_TYPE type;
  const char* nom;
};
const Chainage CHAINAGES[] = {
    {CHAIN_BOTTOM_RIGHT_UP_ZZ, "BOTTOM_RIGHT_UP_ZZ"}, {CHAIN_BOTTOM_LEFT_UP, "BOTTOM_LEFT_UP"},
    {CHAIN_TOP_RIGHT_DOWN, "TOP_RIGHT_DOWN"},         {CHAIN_TOP_LEFT_DOWN, "TOP_LEFT_DOWN"},
    {CHAIN_BOTTOM_RIGHT_UP, "BOTTOM_RIGHT_UP"},       {CHAIN_TOP_LEFT_DOWN_ZZ, "TOP_LEFT_DOWN_ZZ"},
};
constexpr int NB_CHAINAGES = sizeof(CHAINAGES) / sizeof(CHAINAGES[0]);
int chainage = 0;

uint16_t BLANC, ROUGE, VERT, BLEU, JAUNE, CYAN, GRIS;

// Balles : tableaux statiques, aucune allocation pendant le rendu
calculs::Balle balles[NB_BALLES];
uint16_t couleurBalle[NB_BALLES];

// État de la carte microSD
bool sdMontee = false;
uint32_t sdReussis = 0, sdEchecs = 0, sdDureeMaxMs = 0;

bool monterSD() {
  if (!SD_MMC.setPins(PIN_SD_CLK, PIN_SD_CMD, PIN_SD_D0)) {
    Serial.println("SD : ECHEC setPins");
    return false;
  }
  // Mode 1 bit (second argument = true), sans formatage automatique
  if (!SD_MMC.begin("/sdcard", true, false)) {
    Serial.println("SD : ECHEC du montage (carte absente ou mal enfoncee ?)");
    return false;
  }
  Serial.printf("SD : montee (%llu Mo)\n", SD_MMC.cardSize() / (1024ULL * 1024ULL));
  return true;
}

// Écrit un compteur dans un fichier puis le relit : vrai si la relecture est identique
bool testerSD(uint32_t compteur) {
  char attendu[24], lu[24];
  snprintf(attendu, sizeof(attendu), "compteur=%lu\n", (unsigned long)compteur);

  File f = SD_MMC.open(FICHIER_SD, FILE_WRITE);
  if (!f) return false;
  f.print(attendu);
  f.close();

  f = SD_MMC.open(FICHIER_SD, FILE_READ);
  if (!f) return false;
  const size_t n = f.readBytes(lu, sizeof(lu) - 1);
  f.close();
  lu[n] = '\0';
  return strcmp(lu, attendu) == 0;
}

// Grosse flèche vers le haut, pointe en (cx, y)
void fleche(int16_t cx, int16_t y, uint16_t c) {
  ecran->fillTriangle(cx, y, cx - 8, y + 10, cx + 8, y + 10, c);
  ecran->fillRect(cx - 3, y + 10, 7, 12, c);
}

// Mire fixe, redessinée à chaque image (sous les balles)
void dessinerFond() {
  const int16_t L = ecran->width(), H = ecran->height();  // 128 x 128
  dma->clearScreen();                                     // efface le tampon de dessin d'un coup

  // Cadre blanc sur tout le pourtour : vérifie les bords et la jonction
  ecran->drawRect(0, 0, L, H, BLANC);
  // Ligne grise à la jonction des 2 panneaux (y = 63 | 64)
  ecran->drawFastHLine(1, PANNEAU_H - 1, L - 2, GRIS);

  // Coins : haut-gauche rouge, haut-droit vert, bas-gauche bleu, bas-droit jaune
  ecran->fillRect(1, 1, 6, 6, ROUGE);
  ecran->fillRect(L - 7, 1, 6, 6, VERT);
  ecran->fillRect(1, H - 7, 6, 6, BLEU);
  ecran->fillRect(L - 7, H - 7, 6, 6, JAUNE);

  // Numéros des panneaux (2 en haut, 1 en bas) + flèches vers le haut
  ecran->setTextWrap(false);
  ecran->setTextSize(4);
  ecran->setTextColor(CYAN);
  ecran->setCursor(20, 16);
  ecran->print("2");
  ecran->setCursor(20, 16 + PANNEAU_H);
  ecran->print("1");
  fleche(96, 18, JAUNE);
  fleche(96, 18 + PANNEAU_H, JAUNE);

  // Texte « HAUT » en haut, nom du chaînage en bas
  ecran->setTextSize(1);
  ecran->setTextColor(BLANC);
  ecran->setCursor(52, 4);
  ecran->print("HAUT");
  ecran->setTextColor(VERT);
  ecran->setCursor(4, H - 18);
  ecran->print(CHAINAGES[chainage].nom);

  // État de la carte microSD, testée en continu pendant l'animation
  static char texteSD[24];
  if (!sdMontee) {
    snprintf(texteSD, sizeof(texteSD), "SD ABSENTE");
  } else if (sdEchecs > 0) {
    snprintf(texteSD, sizeof(texteSD), "SD ECHEC %lu", (unsigned long)sdEchecs);
  } else {
    snprintf(texteSD, sizeof(texteSD), "SD OK %lu", (unsigned long)sdReussis);
  }
  ecran->setTextColor(sdMontee && sdEchecs == 0 ? VERT : ROUGE);
  ecran->setCursor(4, 54);
  ecran->print(texteSD);
}

// Position, vitesse, taille et couleur au hasard pour chaque balle
void lancerBalles() {
  for (int i = 0; i < NB_BALLES; i++) {
    calculs::Balle& b = balles[i];
    b.r = 1 + random(3);  // rayon 1 à 3 px
    b.x = random(10, 118);
    b.y = random(10, 118);
    const float vitesse = 1.5f + random(250) / 100.0f;  // 1,5 à 4 px par image
    const float angle = random(360) * PI / 180.0f;
    b.vx = vitesse * cosf(angle);
    b.vy = vitesse * sinf(angle);
    // Couleur vive : une teinte au hasard sur la roue des couleurs
    const uint8_t t = random(256);
    const uint8_t r = t < 85 ? 255 - t * 3 : (t < 170 ? 0 : (t - 170) * 3);
    const uint8_t g = t < 85 ? t * 3 : (t < 170 ? 255 - (t - 85) * 3 : 0);
    const uint8_t bl = t < 85 ? 0 : (t < 170 ? (t - 85) * 3 : 255 - (t - 170) * 3);
    couleurBalle[i] = ecran->color565(r, g, bl);
  }
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println("=== Diagnostic ecran 128x128 (2 panneaux) + balles ===");
  pinMode(PIN_BTN_BOOT, INPUT_PULLUP);
  randomSeed(esp_random());

  if (!SD_APRES_ECRAN) sdMontee = monterSD();  // avant l'écran : méthode des exemples Waveshare

  HUB75_I2S_CFG::i2s_pins pins = {HUB75_R1, HUB75_G1,  HUB75_B1, HUB75_R2, HUB75_G2,
                                  HUB75_B2, HUB75_A,   HUB75_B,  HUB75_C,  HUB75_D,
                                  HUB75_E,  HUB75_LAT, HUB75_OE, HUB75_CLK};  // ordre imposé, ne pas changer

  // Tampon DMA de 256x64 (2 panneaux à la suite) + géométrie de la grille
  auto cfg = Ecran::makeDMAConfig(PANNEAU_L, PANNEAU_H, RANGEES, COLONNES, pins);
  cfg.clkphase = false;                 // validé sur les panneaux
  cfg.driver = HUB75_I2S_CFG::FM6126A;  // validé sur les panneaux
  cfg.double_buff = true;               // on dessine en coulisse, puis on bascule
  cfg.min_refresh_rate = 120;           // rafraîchissement visé (défaut 60)

  dma = new MatrixPanel_I2S_DMA(cfg);
  if (!dma->begin()) {
    Serial.println("ECHEC init HUB75");
    while (true) delay(1000);
  }
  dma->setBrightness8(LUMINOSITE);

  if (SD_APRES_ECRAN) sdMontee = monterSD();  // après l'écran : pour comparer

  ecran = new Ecran(*dma, cfg);
  ecran->setChainType(CHAINAGES[chainage].type);
  Serial.printf("Ecran virtuel : %d x %d, %d balles\n", ecran->width(), ecran->height(), NB_BALLES);
  Serial.printf("Chainage : %s\n", CHAINAGES[chainage].nom);

  BLANC = ecran->color565(255, 255, 255);
  ROUGE = ecran->color565(255, 0, 0);
  VERT = ecran->color565(0, 255, 0);
  BLEU = ecran->color565(0, 0, 255);
  JAUNE = ecran->color565(255, 200, 0);
  CYAN = ecran->color565(0, 255, 255);
  GRIS = ecran->color565(60, 60, 60);
  lancerBalles();
}

void loop() {
  // Pas d'attente ici : flipDMABuffer() attend la fin de l'image en cours,
  // ce qui cale l'animation sur le rafraîchissement de l'écran
  static uint32_t debutMesure = 0, nbImages = 0, dureeDessin = 0;
  const uint32_t maintenant = millis();

  // Dessin de l'image complète dans le tampon caché
  const uint32_t t0 = micros();
  dessinerFond();
  for (int i = 0; i < NB_BALLES; i++) {
    calculs::avancerBalle(balles[i], 1, 1, ecran->width() - 2, ecran->height() - 2);
    ecran->fillCircle(lroundf(balles[i].x), lroundf(balles[i].y), balles[i].r, couleurBalle[i]);
  }
  dureeDessin += micros() - t0;
  dma->flipDMABuffer();  // affiche l'image d'un coup : pas de scintillement

  // Test de la carte microSD, pendant que l'écran tourne
  static uint32_t prochainSD = 0;
  if (sdMontee && (int32_t)(maintenant - prochainSD) >= 0) {
    prochainSD = maintenant + PERIODE_SD_MS;
    const uint32_t debutSD = millis();
    const bool ok = testerSD(sdReussis + sdEchecs);
    const uint32_t dureeSD = millis() - debutSD;
    if (dureeSD > sdDureeMaxMs) sdDureeMaxMs = dureeSD;
    if (ok) {
      sdReussis++;
    } else {
      sdEchecs++;
    }
    Serial.printf("SD : %s en %lu ms\n", ok ? "ecriture + relecture OK" : "ECHEC", (unsigned long)dureeSD);
  }

  // Images par seconde et temps de dessin, toutes les 2 s
  nbImages++;
  if (maintenant - debutMesure >= 2000) {
    Serial.printf("%.1f images/s, dessin %.1f ms par image | SD : %lu OK, %lu echec(s), max %lu ms\n",
                  nbImages * 1000.0f / (maintenant - debutMesure), dureeDessin / 1000.0f / nbImages,
                  (unsigned long)sdReussis, (unsigned long)sdEchecs, (unsigned long)sdDureeMaxMs);
    debutMesure = maintenant;
    nbImages = 0;
    dureeDessin = 0;
  }

  // BOOT : type de chaînage suivant
  if (digitalRead(PIN_BTN_BOOT) == LOW) {
    while (digitalRead(PIN_BTN_BOOT) == LOW) delay(10);
    chainage = (chainage + 1) % NB_CHAINAGES;
    ecran->setChainType(CHAINAGES[chainage].type);
    Serial.printf("Chainage : %s\n", CHAINAGES[chainage].nom);
  }
}
