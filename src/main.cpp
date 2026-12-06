// Programme principal (environnement "pixel").
// Pour l'instant : démonstration des modules Stockage, Ecran, Entrees (lib/noyau) et Arene
// (lib/arene).
// Au démarrage : SD montée AVANT l'écran, petit fichier écrit puis relu, racine de la carte
// listée sur le port série ; arène de 8 Mo réservée en PSRAM, /debit.bin (4 Mo) chargé dedans
// puis arène vidée ; entrées démarrées (accéléromètre + bouton BOOT, tâche sur le cœur 0).
// À l'écran : cadre, texte, état de la SD, compteurs BOOT / secousses et niveau à bulle
// (le point bouge quand on incline la carte, le cercle devient rouge à chaque secousse).
// Port série : chaque événement ; toutes les 2 s images/s, dessin, inclinaison, mémoire.
// Le menu et les jeux remplaceront progressivement cette démonstration.
#include <Arduino.h>

#include "arene.h"
#include "board_pins.h"
#include "calculs.h"
#include "ecran.h"
#include "entrees.h"
#include "stockage.h"

constexpr uint8_t LUMINOSITE = 200;
const char* const FICHIER_TEST = "pixel_test.txt";  // relatif : à la racine (dossier de jeu vide)

constexpr size_t TAILLE_ARENE = 8 * 1024 * 1024;   // 8 Mo de PSRAM pour les jeux
const char* const FICHIER_GROS = "/debit.bin";     // 4 Mo, créé par diag_sd_debit
constexpr size_t TAILLE_DEMO = 4 * 1024 * 1024;

noyau::Stockage stockage;
noyau::Ecran ecran;
noyau::Arene arene;
noyau::Entrees entrees;
char etatSD[24] = "SD ABSENTE";

// Niveau à bulle
constexpr int16_t BULLE_CX = 64, BULLE_CY = 86, BULLE_RAYON = 36;
constexpr float PX_PAR_DEGRE = 1.0f;  // 36° d'inclinaison = bord du cercle
uint32_t nbBoutons = 0, nbSecousses = 0, finFlashSecousse = 0;

uint16_t BLANC, CYAN, JAUNE, VERT, ROUGE, GRIS;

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

void afficherArene(const char* etape) {
  Serial.printf("Arene [%s] : utilise %u o, libre %u o, pic %u o\n", etape, (unsigned)arene.utilise(),
                (unsigned)arene.libre(), (unsigned)arene.pic());
}

// Réserve l'arène en PSRAM, y charge un gros fichier comme le ferait un jeu, puis la vide
void testerArene() {
  void* bloc = heap_caps_malloc(TAILLE_ARENE, MALLOC_CAP_SPIRAM);  // une seule fois
  arene.initialiser(bloc, TAILLE_ARENE);
  if (!arene.estPrete()) {
    Serial.println("Arene : ECHEC de la reservation en PSRAM");
    return;
  }
  Serial.printf("Arene : %u Mo reserves en PSRAM\n", (unsigned)(TAILLE_ARENE / (1024 * 1024)));

  // Comme un jeu au chargement : un gros tampon pris dans l'arène
  uint8_t* tampon = arene.allouer<uint8_t>(TAILLE_DEMO);
  const uint32_t t0 = millis();
  size_t lus = 0;
  if (tampon && stockage.estMontee() && stockage.taille(FICHIER_GROS) > 0) {
    lus = stockage.lire(FICHIER_GROS, tampon, TAILLE_DEMO);
    Serial.printf("Arene : %s charge (%u o) en %lu ms\n", FICHIER_GROS, (unsigned)lus,
                  (unsigned long)(millis() - t0));
  } else if (tampon) {
    memset(tampon, 0x5A, TAILLE_DEMO);  // pas de fichier : on remplit simplement la mémoire
    Serial.printf("Arene : %s absent, 4 Mo remplis en %lu ms\n", FICHIER_GROS, (unsigned long)(millis() - t0));
  }
  arene.allouer<uint32_t>(1000);  // une deuxième petite allocation, à la suite
  afficherArene("jeu charge");
  arene.vider();                  // comme à la sortie du jeu
  afficherArene("apres vider");
  Serial.printf("Arene : refus attendu d'une demande trop grande : %s\n",
                arene.allouer(TAILLE_ARENE + 1) == nullptr ? "OK" : "ECHEC");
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
  testerArene();

  const bool entreesOk = entrees.demarrer(PIN_I2C_SDA, PIN_I2C_SCL, PIN_BTN_BOOT);
  Serial.printf("Entrees : %s, accelerometre %s\n", entreesOk ? "demarrees" : "ECHEC",
                entrees.accelerometreOk() ? "OK" : "ABSENT");
  afficherMemoire();

  auto& g = ecran.gfx();
  BLANC = g.color565(255, 255, 255);
  CYAN = g.color565(0, 255, 255);
  JAUNE = g.color565(255, 200, 0);
  VERT = g.color565(0, 255, 0);
  ROUGE = g.color565(255, 0, 0);
  GRIS = g.color565(70, 70, 70);
}

// Événements reçus depuis l'image précédente
void traiterEntrees() {
  noyau::Evenement e;
  while (entrees.prochain(e)) {
    if (e.type == noyau::TypeEvenement::Bouton) nbBoutons++;
    if (e.type == noyau::TypeEvenement::Secousse) {
      nbSecousses++;
      finFlashSecousse = millis() + 300;
    }
    Serial.printf("Evenement : %s (joueur %u)\n", noyau::Entrees::nom(e.type), e.joueur);
  }
}

void loop() {
  static uint32_t debutMesure = 0, nbImages = 0, dureeDessin = 0;
  auto& g = ecran.gfx();
  traiterEntrees();
  const noyau::Inclinaison incl = entrees.inclinaison();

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
  g.setTextColor(BLANC);
  g.setCursor(4, 38);
  g.printf("BOOT %lu  SECOUSSE %lu", (unsigned long)nbBoutons, (unsigned long)nbSecousses);

  // Niveau à bulle : cercle (rouge juste après une secousse), croix au centre, bulle
  const bool flash = (int32_t)(finFlashSecousse - millis()) > 0;
  g.drawCircle(BULLE_CX, BULLE_CY, BULLE_RAYON, flash ? ROUGE : GRIS);
  g.drawFastHLine(BULLE_CX - 4, BULLE_CY, 9, GRIS);
  g.drawFastVLine(BULLE_CX, BULLE_CY - 4, 9, GRIS);
  if (incl.valide) {
    float dx = incl.roulis * PX_PAR_DEGRE, dy = incl.tangage * PX_PAR_DEGRE;
    const float d = sqrtf(dx * dx + dy * dy), dmax = BULLE_RAYON - 5;
    if (d > dmax) {  // reste dans le cercle
      dx *= dmax / d;
      dy *= dmax / d;
    }
    g.fillCircle(BULLE_CX + lroundf(dx), BULLE_CY + lroundf(dy), 4, flash ? ROUGE : VERT);
  } else {
    g.setTextColor(ROUGE);
    g.setCursor(28, 82);
    g.print("PAS D'ACCELERO");
  }
  dureeDessin += micros() - t0;
  ecran.afficher();

  nbImages++;
  const uint32_t maintenant = millis();
  if (maintenant - debutMesure >= 2000) {
    Serial.printf("%.1f images/s, dessin %.1f ms | roulis %.1f, tangage %.1f, total %.2f g | ",
                  nbImages * 1000.0f / (maintenant - debutMesure), dureeDessin / 1000.0f / nbImages, incl.roulis,
                  incl.tangage, incl.total);
    afficherMemoire();
    debutMesure = maintenant;
    nbImages = 0;
    dureeDessin = 0;
  }
}
