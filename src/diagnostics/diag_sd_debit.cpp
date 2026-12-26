// Diagnostic du débit de la carte microSD, dans les conditions d'une partie :
// écran 128x128 allumé (couleur 6 bits, comme avec le Wi-Fi) et Wi-Fi en point d'accès.
// Les tests tournent dans une tâche sur le cœur 0 ; le rendu reste sur le cœur 1 et
// mesure les images/s et l'image la plus longue pendant chaque test.
//   1. Écriture : crée une fois /debit.bin (4 Mo), gardé sur la carte pour les fois suivantes
//   2. Copie en PSRAM : lecture complète du fichier par blocs de 4, 16 et 64 Ko (directement
//      en PSRAM), et par blocs de 4 Ko via un petit tampon en mémoire interne ; contenu vérifié
//   3. Lecture au fur et à mesure, au rythme d'un WAV (sans son) : 16 kHz mono 16 bits
//      (32 Ko/s) puis 48 kHz stéréo 16 bits (192 Ko/s), 10 s chacun, blocs de 4 Ko
// Résultats : tableau sur le port série, résumé à l'écran. BOOT relance les tests.
#include <Arduino.h>
#include <ESP32-HUB75-MatrixPanel-I2S-DMA.h>
#include <FS.h>
#include <SD_MMC.h>
#include <WiFi.h>

#include <ESP32-HUB75-VirtualMatrixPanel_T.hpp>

#include "board_pins.h"
#include "calculs.h"

// ----- Réglages -----
const char* const WIFI_NOM = "PixelLED";
const char* const WIFI_MDP = "pixelled123";

constexpr uint16_t PANNEAU_L = 128;
constexpr uint16_t PANNEAU_H = 64;
constexpr uint16_t RANGEES = 2;
constexpr uint16_t COLONNES = 1;
constexpr uint8_t LUMINOSITE = 128;
constexpr int NB_BALLES = 10;

const char* const FICHIER = "/debit.bin";
constexpr size_t TAILLE_FICHIER = 4 * 1024 * 1024;  // 4 Mo
constexpr size_t BLOC_ECRITURE = 64 * 1024;
constexpr size_t BLOC_INTERNE = 4 * 1024;
constexpr size_t BLOC_FLUX = 4 * 1024;
constexpr int64_t DUREE_FLUX_US = 10 * 1000000LL;  // 10 s par rythme
constexpr float MO = 1024.0f * 1024.0f;

// ----- Écran (configuration de diag_wifi : couleur 6 bits pour laisser de la place au Wi-Fi) -----
using Ecran = VirtualMatrixPanel_T<CHAIN_BOTTOM_RIGHT_UP_ZZ>;
MatrixPanel_I2S_DMA* dma = nullptr;
Ecran* ecran = nullptr;
uint16_t BLANC, VERT, JAUNE, ROUGE, CYAN;
calculs::Balle balles[NB_BALLES];

// ----- Étapes des tests (une mesure d'images/s par étape) -----
enum Etape : int { Attente, Ecriture, Lecture4K, Lecture16K, Lecture64K, Lecture4KInterne, Flux32, Flux192, NB_ETAPES };
const char* const NOMS_ETAPES[NB_ETAPES] = {"attente",        "ecriture 64 Ko",      "lecture 4 Ko",
                                            "lecture 16 Ko",  "lecture 64 Ko",       "lecture 4 Ko interne",
                                            "flux 32 Ko/s",   "flux 192 Ko/s"};
volatile int etape = Attente;

// Résultats, écrits par la tâche des tests (cœur 0), lus par le rendu (cœur 1) pour l'affichage
struct Resultats {
  float ecritureMoS = 0;      // 0 = fichier déjà présent, pas d'écriture
  float lectureMoS[4] = {};   // 4K, 16K, 64K, 4K interne
  bool lectureOk[4] = {};     // contenu vérifié
  uint32_t ms1Mo = 0;         // chargement de 1 Mo en PSRAM (blocs de 64 Ko)
  uint32_t fluxMaxMs[2] = {}; // pire durée de lecture d'un bloc de 4 Ko
  uint32_t fluxPeriodeMs[2] = {};
  uint32_t fluxRetards[2] = {};  // blocs plus longs à lire que leur durée d'écoute
  bool fluxSuit[2] = {};
  bool fini = false;
  bool erreur = false;
};
Resultats res;

// Mesures de fluidité par étape (écrites par le rendu)
float fpsMin[NB_ETAPES];
uint32_t imageMaxMs[NB_ETAPES];

// Tampons alloués une fois au démarrage
uint8_t* tamponPsram = nullptr;   // 4 Mo en PSRAM
uint8_t* tamponInterne = nullptr; // 4 Ko en mémoire interne (DMA)

TaskHandle_t tacheTests = nullptr;
bool sdMontee = false;

// ===== Outils =====
inline uint32_t motAttendu(size_t i) { return (uint32_t)i ^ 0xA5A5A5A5u; }  // contenu du fichier de test

void remplirMotif(uint8_t* p, size_t octets) {
  uint32_t* m = reinterpret_cast<uint32_t*>(p);
  for (size_t i = 0; i < octets / 4; i++) m[i] = motAttendu(i);
}

bool verifierMotif(const uint8_t* p, size_t octets) {
  const uint32_t* m = reinterpret_cast<const uint32_t*>(p);
  for (size_t i = 0; i < octets / 4; i++) {
    if (m[i] != motAttendu(i)) return false;
  }
  return true;
}

bool monterSD() {
  if (!SD_MMC.setPins(PIN_SD_CLK, PIN_SD_CMD, PIN_SD_D0)) {
    Serial.println("SD : ECHEC setPins");
    return false;
  }
  if (!SD_MMC.begin("/sdcard", true, false)) {  // mode 1 bit, sans formatage
    Serial.println("SD : ECHEC du montage (carte absente ou mal enfoncee ?)");
    return false;
  }
  Serial.printf("SD : montee (%llu Mo, %llu Mo libres)\n", SD_MMC.cardSize() / (1024ULL * 1024ULL),
                (SD_MMC.totalBytes() - SD_MMC.usedBytes()) / (1024ULL * 1024ULL));
  return true;
}

// ===== Test 1 : écriture du fichier (seulement s'il n'existe pas déjà) =====
bool preparerFichier() {
  File f = SD_MMC.open(FICHIER, FILE_READ);
  if (f && f.size() == TAILLE_FICHIER) {
    f.close();
    Serial.printf("Ecriture : %s deja present (4 Mo), pas reecrit\n", FICHIER);
    return true;
  }
  if (f) f.close();

  etape = Ecriture;
  remplirMotif(tamponPsram, TAILLE_FICHIER);
  f = SD_MMC.open(FICHIER, FILE_WRITE);
  if (!f) return false;
  const int64_t t0 = esp_timer_get_time();
  for (size_t pos = 0; pos < TAILLE_FICHIER; pos += BLOC_ECRITURE) {
    if (f.write(tamponPsram + pos, BLOC_ECRITURE) != BLOC_ECRITURE) {
      f.close();
      return false;
    }
  }
  f.close();  // inclut l'écriture effective sur la carte
  const float s = (esp_timer_get_time() - t0) / 1e6f;
  res.ecritureMoS = TAILLE_FICHIER / MO / s;
  Serial.printf("Ecriture : 4 Mo en %.2f s = %.2f Mo/s\n", s, res.ecritureMoS);
  return true;
}

// ===== Test 2 : lecture complète du fichier en PSRAM =====
// Retourne le débit en Mo/s (0 si erreur) ; via un tampon interne si tamponInt != nullptr
float lireEnPsram(size_t bloc, uint8_t* tamponInt, bool& ok) {
  memset(tamponPsram, 0, TAILLE_FICHIER);
  File f = SD_MMC.open(FICHIER, FILE_READ);
  if (!f) {
    ok = false;
    return 0;
  }
  const int64_t t0 = esp_timer_get_time();
  for (size_t pos = 0; pos < TAILLE_FICHIER; pos += bloc) {
    uint8_t* dest = tamponInt ? tamponInt : tamponPsram + pos;
    if (f.read(dest, bloc) != bloc) {
      f.close();
      ok = false;
      return 0;
    }
    if (tamponInt) memcpy(tamponPsram + pos, tamponInt, bloc);
    if (pos + bloc == 1024 * 1024 && bloc == 64 * 1024) res.ms1Mo = (esp_timer_get_time() - t0) / 1000;
  }
  const float s = (esp_timer_get_time() - t0) / 1e6f;
  f.close();
  ok = verifierMotif(tamponPsram, TAILLE_FICHIER);
  return TAILLE_FICHIER / MO / s;
}

// ===== Test 3 : lecture au rythme d'un WAV =====
void lireEnFlux(uint32_t octetsParSeconde, int i) {
  File f = SD_MMC.open(FICHIER, FILE_READ);
  if (!f) {
    res.erreur = true;
    return;
  }
  const int64_t periodeUs = (int64_t)BLOC_FLUX * 1000000LL / octetsParSeconde;
  res.fluxPeriodeMs[i] = periodeUs / 1000;
  int64_t echeance = esp_timer_get_time();
  const int64_t fin = echeance + DUREE_FLUX_US;
  uint32_t maxUs = 0, retards = 0;
  size_t lus = 0, pos = 0;
  while (esp_timer_get_time() < fin) {
    while (esp_timer_get_time() < echeance) vTaskDelay(1);  // attend le moment du bloc suivant
    const int64_t t0 = esp_timer_get_time();
    if (f.read(tamponPsram + pos, BLOC_FLUX) != BLOC_FLUX) {  // fin du fichier : on reprend au début
      f.seek(0);
      f.read(tamponPsram + pos, BLOC_FLUX);
    }
    const uint32_t d = esp_timer_get_time() - t0;
    if (d > maxUs) maxUs = d;
    if (d > periodeUs) retards++;
    pos = (pos + BLOC_FLUX) % (64 * 1024);  // anneau de 64 Ko, comme un futur tampon audio
    lus += BLOC_FLUX;
    echeance += periodeUs;
  }
  f.close();
  res.fluxMaxMs[i] = (maxUs + 999) / 1000;
  res.fluxRetards[i] = retards;
  // Le rythme est tenu si on a lu au moins 99 % de ce que la lecture du son aurait consommé
  res.fluxSuit[i] = lus >= (size_t)(octetsParSeconde * (DUREE_FLUX_US / 1e6) * 0.99);
  Serial.printf("Flux %lu Ko/s : %u Ko lus en 10 s, %s, bloc le plus long %lu ms (periode %lu ms), %lu bloc(s) en retard\n",
                (unsigned long)(octetsParSeconde / 1024), (unsigned)(lus / 1024), res.fluxSuit[i] ? "rythme tenu" : "RYTHME NON TENU",
                (unsigned long)res.fluxMaxMs[i], (unsigned long)res.fluxPeriodeMs[i], (unsigned long)retards);
}

// Une ligne du bilan, suivie d'une courte pause : envoyées d'un coup, les lignes
// débordent le tampon de l'USB série et des caractères sont perdus
template <typename... Args>
void ligneBilan(const char* format, Args... args) {
  Serial.printf(format, args...);
  vTaskDelay(pdMS_TO_TICKS(20));
}

void afficherBilan() {
  ligneBilan("\n===== Bilan debit SD (ecran + Wi-Fi allumes) =====\n");
  if (res.ecritureMoS > 0) ligneBilan("Ecriture 4 Mo (blocs 64 Ko)   : %.2f Mo/s\n", res.ecritureMoS);
  const char* noms[4] = {"blocs 4 Ko", "blocs 16 Ko", "blocs 64 Ko", "blocs 4 Ko via interne"};
  for (int i = 0; i < 4; i++) {
    ligneBilan("Lecture 4 Mo en PSRAM, %-22s : %.2f Mo/s, contenu %s\n", noms[i], res.lectureMoS[i],
               res.lectureOk[i] ? "OK" : "ERRONE");
  }
  ligneBilan("Chargement de 1 Mo en PSRAM (64 Ko) : %lu ms\n", (unsigned long)res.ms1Mo);
  for (int i = 0; i < 2; i++) {
    ligneBilan("Flux %s : %s, bloc le plus long %lu ms (periode %lu ms), %lu bloc(s) en retard\n",
               i ? "192 Ko/s" : "32 Ko/s ", res.fluxSuit[i] ? "rythme tenu" : "RYTHME NON TENU",
               (unsigned long)res.fluxMaxMs[i], (unsigned long)res.fluxPeriodeMs[i], (unsigned long)res.fluxRetards[i]);
  }
  ligneBilan("Images/s par etape (minimum sur 1 s) et image la plus longue :\n");
  for (int e = Ecriture; e < NB_ETAPES; e++) {
    if (fpsMin[e] > 0) ligneBilan("  %-22s : %.1f images/s min, image max %lu ms\n", NOMS_ETAPES[e], fpsMin[e],
                                  (unsigned long)imageMaxMs[e]);
  }
  ligneBilan("Memoire interne libre : %u o (min %u o)\n", (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL));
  ligneBilan("BOOT : relancer les tests\n");
}

// ===== Tâche des tests (cœur 0) : attend un signal, lance tous les tests =====
void tacheDesTests(void*) {
  while (true) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    res = Resultats{};
    for (int e = 0; e < NB_ETAPES; e++) {
      fpsMin[e] = 0;
      imageMaxMs[e] = 0;
    }
    Serial.println("\n--- Debut des tests de debit ---");

    if (!preparerFichier()) {
      Serial.println("ECHEC de l'ecriture du fichier de test");
      res.erreur = true;
    } else {
      const size_t blocs[4] = {4 * 1024, 16 * 1024, 64 * 1024, BLOC_INTERNE};
      for (int i = 0; i < 4; i++) {
        etape = Lecture4K + i;
        const bool interne = (i == 3);
        if (interne && !tamponInterne) continue;
        res.lectureMoS[i] = lireEnPsram(blocs[i], interne ? tamponInterne : nullptr, res.lectureOk[i]);
        Serial.printf("%s : %.2f Mo/s, contenu %s\n", NOMS_ETAPES[etape], res.lectureMoS[i],
                      res.lectureOk[i] ? "OK" : "ERRONE");
      }
      etape = Flux32;
      lireEnFlux(16000 * 2, 0);        // 16 kHz mono 16 bits
      etape = Flux192;
      lireEnFlux(48000 * 2 * 2, 1);    // 48 kHz stéréo 16 bits
    }
    vTaskDelay(pdMS_TO_TICKS(1100));  // laisse le rendu enregistrer la dernière seconde
    etape = Attente;
    res.fini = true;
    afficherBilan();
  }
}

// ===== Rendu (cœur 1) =====
void dessiner(float fps) {
  dma->clearScreen();
  for (calculs::Balle& b : balles) {
    calculs::avancerBalle(b, 1, 1, 126, 126);
    ecran->fillCircle(lroundf(b.x), lroundf(b.y), b.r, CYAN);
  }

  static char ligne[32];
  ecran->setTextSize(1);
  auto ecrire = [&](int y, uint16_t c) {
    ecran->setTextColor(c);
    ecran->setCursor(2, y);
    ecran->print(ligne);
  };

  snprintf(ligne, sizeof(ligne), "SD DEBIT %.0f img/s", fps);
  ecrire(2, BLANC);
  if (!sdMontee) {
    snprintf(ligne, sizeof(ligne), "SD ABSENTE");
    ecrire(14, ROUGE);
    return;
  }
  snprintf(ligne, sizeof(ligne), "%s", res.fini ? (res.erreur ? "ERREUR" : "FINI (BOOT)") : NOMS_ETAPES[etape]);
  ecrire(14, res.erreur ? ROUGE : JAUNE);

  if (res.ecritureMoS > 0) {
    snprintf(ligne, sizeof(ligne), "ECR   %.2f Mo/s", res.ecritureMoS);
    ecrire(28, BLANC);
  }
  const char* noms[4] = {"4K", "16K", "64K", "4Ki"};
  for (int i = 0; i < 4; i++) {
    if (res.lectureMoS[i] <= 0) continue;
    snprintf(ligne, sizeof(ligne), "%-5s %.2f Mo/s", noms[i], res.lectureMoS[i]);
    ecrire(40 + i * 10, res.lectureOk[i] ? VERT : ROUGE);
  }
  for (int i = 0; i < 2; i++) {
    if (res.fluxPeriodeMs[i] == 0 || (etape == Flux32 + i)) continue;
    snprintf(ligne, sizeof(ligne), "%s max %lums", i ? "F192" : "F32 ", (unsigned long)res.fluxMaxMs[i]);
    ecrire(88 + i * 10, res.fluxSuit[i] ? VERT : ROUGE);
  }
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println("=== Diagnostic debit carte microSD (ecran + Wi-Fi allumes) ===");
  pinMode(PIN_BTN_BOOT, INPUT_PULLUP);

  // Tampon de 4 Mo en PSRAM, alloué une seule fois
  tamponPsram = static_cast<uint8_t*>(heap_caps_malloc(TAILLE_FICHIER, MALLOC_CAP_SPIRAM));
  if (!tamponPsram) {
    Serial.println("ECHEC allocation de 4 Mo en PSRAM");
    while (true) delay(1000);
  }

  // 1. SD avant l'écran (validé)
  sdMontee = monterSD();

  // 2. Écran (même profondeur de couleur que diag_wifi / diag_wifi_psram)
  HUB75_I2S_CFG::i2s_pins pins = {HUB75_R1, HUB75_G1,  HUB75_B1, HUB75_R2, HUB75_G2,
                                  HUB75_B2, HUB75_A,   HUB75_B,  HUB75_C,  HUB75_D,
                                  HUB75_E,  HUB75_LAT, HUB75_OE, HUB75_CLK};  // ordre imposé
  auto cfg = Ecran::makeDMAConfig(PANNEAU_L, PANNEAU_H, RANGEES, COLONNES, pins);
  cfg.clkphase = false;
  cfg.driver = HUB75_I2S_CFG::FM6126A;
  cfg.double_buff = true;
  cfg.min_refresh_rate = 120;
#if defined(SPIRAM_DMA_BUFFER)
  cfg.setPixelColorDepthBits(8);  // diag_sd_debit_psram : tampons de l'écran en PSRAM, 8 bits
#else
  cfg.setPixelColorDepthBits(6);  // tampons en mémoire interne : 6 bits pour laisser la place au Wi-Fi
#endif
  dma = new MatrixPanel_I2S_DMA(cfg);
  if (!dma->begin()) {
    Serial.println("ECHEC init HUB75");
    while (true) delay(1000);
  }
  dma->setBrightness8(LUMINOSITE);
  ecran = new Ecran(*dma, cfg);
  BLANC = ecran->color565(255, 255, 255);
  VERT = ecran->color565(0, 255, 0);
  JAUNE = ecran->color565(255, 200, 0);
  ROUGE = ecran->color565(255, 0, 0);
  CYAN = ecran->color565(0, 120, 160);

  randomSeed(esp_random());
  for (calculs::Balle& b : balles) {
    b.r = 1;
    b.x = random(10, 118);
    b.y = random(10, 118);
    const float angle = random(360) * PI / 180.0f;
    b.vx = 2.0f * cosf(angle);
    b.vy = 2.0f * sinf(angle);
  }

  // Tâche des tests sur le cœur 0 (créée avant le Wi-Fi pour sa pile en mémoire interne)
  xTaskCreatePinnedToCore(tacheDesTests, "tests_sd", 6144, nullptr, 1, &tacheTests, 0);

  // 3. Wi-Fi en point d'accès (sans page web : seulement pour être dans les conditions d'une partie)
  WiFi.mode(WIFI_AP);
  if (!WiFi.softAP(WIFI_NOM, WIFI_MDP)) Serial.println("ECHEC du point d'acces Wi-Fi");
  WiFi.setSleep(false);

  // Petit tampon en mémoire interne, pour comparer avec la lecture directe en PSRAM
  tamponInterne = static_cast<uint8_t*>(heap_caps_malloc(BLOC_INTERNE, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA));
  Serial.printf("Memoire interne libre : %u o, PSRAM libre : %u o\n",
                (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));

  if (sdMontee) xTaskNotifyGive(tacheTests);  // lance les tests
}

void loop() {
  // Pas d'attente : flipDMABuffer() cale la boucle sur le rafraîchissement de l'écran
  static uint32_t debutMesure = 0, nbImages = 0, derniereImage = 0;
  static float fps = 0;
  const uint32_t maintenant = millis();

  // Image la plus longue de l'étape en cours (saccade éventuelle)
  const int e = etape;
  if (derniereImage && maintenant - derniereImage > imageMaxMs[e]) imageMaxMs[e] = maintenant - derniereImage;
  derniereImage = maintenant;

  dessiner(fps);
  dma->flipDMABuffer();

  nbImages++;
  if (maintenant - debutMesure >= 1000) {
    fps = nbImages * 1000.0f / (maintenant - debutMesure);
    if (fpsMin[e] == 0 || fps < fpsMin[e]) fpsMin[e] = fps;
    debutMesure = maintenant;
    nbImages = 0;
  }

  // BOOT : relance les tests s'ils sont finis
  if (digitalRead(PIN_BTN_BOOT) == LOW) {
    while (digitalRead(PIN_BTN_BOOT) == LOW) delay(10);
    if (sdMontee && (res.fini || etape == Attente)) {
      res.fini = false;
      xTaskNotifyGive(tacheTests);
    }
  }
}
