// Programme principal (environnement "pixel").
// Pour l'instant : démonstration des modules Stockage, Ecran, Entrees, Audio, Reseau
// (lib/noyau) et Arene (lib/arene).
// Au démarrage : SD montée AVANT l'écran, petit fichier écrit puis relu, racine de la carte
// listée sur le port série ; arène de 8 Mo réservée en PSRAM, /debit.bin (4 Mo) chargé dedans
// puis arène vidée ; entrées démarrées (accéléromètre + bouton BOOT, tâche sur le cœur 0) ;
// audio démarré (tâche sur le cœur 0), sons du dossier /sons de la SD listés, son de secousse
// chargé dans l'arène (/sons/secousse.wav, sinon un bip fabriqué).
// BOOT : joue le son suivant de /sons (lu en continu depuis la SD).
// Secousse : joue le son de secousse (depuis la mémoire).
// Téléphones (Wi-Fi PixelLED / pixelled123, puis http://192.168.4.1 ; page envoyée avec
// « pio run -e pixel -t uploadfs ») : 4 joueurs ; chaque commande est renvoyée en texte à tous,
// le dé est tiré par la carte et animé sur tous les téléphones, « Recalibrer » reprend la
// position à plat.
// À l'écran : état de la SD, compteurs BOOT / secousses ; pendant un son, son nom et sa
// progression, sinon le niveau des 2 micros ; les 4 joueurs (couleur, dernière commande) ;
// l'inclinaison et le dernier dé (couleur du joueur).
// Port série : chaque événement ; toutes les 2 s images/s, dessin, inclinaison, mémoire.
// Le menu et les jeux remplaceront progressivement cette démonstration.
#include <Arduino.h>

#include "arene.h"
#include "audio.h"
#include "board_pins.h"
#include "calculs.h"
#include "ecran.h"
#include "entrees.h"
#include "reseau.h"
#include "stockage.h"

constexpr uint8_t LUMINOSITE = 200;
const char* const FICHIER_TEST = "pixel_test.txt";  // relatif : à la racine (dossier de jeu vide)

constexpr size_t TAILLE_ARENE = 8 * 1024 * 1024;   // 8 Mo de PSRAM pour les jeux
const char* const FICHIER_GROS = "/debit.bin";     // 4 Mo, créé par diag_sd_debit
constexpr size_t TAILLE_DEMO = 4 * 1024 * 1024;

const char* const WIFI_NOM = "PixelLED";
const char* const WIFI_MDP = "pixelled123";  // 8 caractères minimum

const char* const DOSSIER_SONS = "/sons";
const char* const SON_SECOUSSE = "/sons/secousse.wav";
constexpr int MAX_SONS = 16;
constexpr size_t LONGUEUR_NOM = 48;

noyau::Stockage stockage;
noyau::Ecran ecran;
noyau::Arene arene;
noyau::Entrees entrees;
noyau::Audio audio;
noyau::Reseau reseau;
char etatSD[24] = "SD ABSENTE";

// Sons de la démonstration
char sons[MAX_SONS][LONGUEUR_NOM];  // noms des WAV de /sons
int nbSons = 0, prochainSon = 0;
noyau::Son sonSecousse;
char nomEnCours[LONGUEUR_NOM] = "";

uint32_t nbBoutons = 0, nbSecousses = 0;

// Joueurs : dernière commande de chacun, dernier dé
const char* derniereCommande[noyau::Reseau::MAX_JOUEURS + 1] = {};  // indice = numéro du joueur
uint8_t valeurDe = 0, joueurDe = 0;

uint16_t BLANC, CYAN, JAUNE, VERT, ROUGE, GRIS;
uint16_t COULEURS_JOUEURS[noyau::Reseau::MAX_JOUEURS];  // les mêmes que dans data/index.html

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

// Garde les .wav du dossier (sauf les fichiers « ._… » que macOS ajoute sur les cartes)
void ajouterSon(const char* nom, bool estDossier, size_t taille, void*) {
  const size_t n = strlen(nom);
  if (estDossier || nbSons >= MAX_SONS || nom[0] == '.' || n < 5 || n >= LONGUEUR_NOM) return;
  if (strcasecmp(nom + n - 4, ".wav") != 0) return;
  strlcpy(sons[nbSons++], nom, LONGUEUR_NOM);
  Serial.printf("  %-30s %u o\n", nom, (unsigned)taille);
}

// Son de secousse en mémoire : le fichier de la SD, sinon un bip de 150 ms fabriqué ici
void preparerSonSecousse() {
  if (stockage.estMontee() && noyau::Audio::chargerSon(stockage, arene, SON_SECOUSSE, sonSecousse)) {
    Serial.printf("Audio : %s charge en memoire (%lu trames, %lu Hz, %u canal/canaux)\n", SON_SECOUSSE,
                  (unsigned long)sonSecousse.trames, (unsigned long)sonSecousse.frequence, sonSecousse.canaux);
    return;
  }
  constexpr uint32_t FREQ = 48000, TRAMES = FREQ * 150 / 1000, RAMPE = FREQ / 200;  // fondu 5 ms
  int16_t* bip = arene.allouer<int16_t>(TRAMES);
  if (!bip) return;
  for (uint32_t i = 0; i < TRAMES; i++) {
    float env = 1.0f;
    if (i < RAMPE) env = (float)i / RAMPE;
    else if (i > TRAMES - RAMPE) env = (float)(TRAMES - i) / RAMPE;
    bip[i] = (int16_t)(sinf(2.0f * PI * 880.0f * i / FREQ) * 0.25f * env * 32767.0f);
  }
  sonSecousse.donnees = bip;
  sonSecousse.trames = TRAMES;
  sonSecousse.frequence = FREQ;
  sonSecousse.canaux = 1;
  Serial.printf("Audio : %s absent, bip 880 Hz fabrique en memoire\n", SON_SECOUSSE);
}

void demarrerAudio() {
  const noyau::BrochesAudio broches = {PIN_I2S_MCLK, PIN_I2S_BCLK, PIN_I2S_WS, PIN_I2S_DOUT, PIN_I2S_DIN, PIN_PA_EN};
  const bool ok = audio.demarrer(broches, ADDR_ES8311, ADDR_ES7210, stockage);
  Serial.printf("Audio : %s, haut-parleur %s, micros %s\n", ok ? "demarre" : "ECHEC",
                audio.hautParleurOk() ? "OK" : "ECHEC", audio.microsOk() ? "OK" : "ECHEC");
  if (!ok) return;

  Serial.printf("Audio : sons de %s :\n", DOSSIER_SONS);
  if (stockage.lister(DOSSIER_SONS, ajouterSon) < 0) Serial.printf("  (dossier %s absent)\n", DOSSIER_SONS);
  Serial.printf("Audio : %d son(s) WAV\n", nbSons);
  preparerSonSecousse();
  audio.ecouter(true);  // micros mesurés dès qu'aucun son ne joue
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
  demarrerAudio();  // après les entrées : Wire est démarré

  const bool wifiOk = reseau.demarrer(WIFI_NOM, WIFI_MDP, entrees);
  Serial.printf("Reseau : Wi-Fi %s (%s / %s), http://%s, page %s\n", wifiOk ? "demarre" : "ECHEC", WIFI_NOM,
                WIFI_MDP, reseau.adresse().toString().c_str(),
                reseau.pageOk() ? "OK" : "ABSENTE (pio run -e pixel -t uploadfs)");
  afficherMemoire();

  auto& g = ecran.gfx();
  BLANC = g.color565(255, 255, 255);
  CYAN = g.color565(0, 255, 255);
  JAUNE = g.color565(255, 200, 0);
  VERT = g.color565(0, 255, 0);
  ROUGE = g.color565(255, 0, 0);
  GRIS = g.color565(70, 70, 70);
  COULEURS_JOUEURS[0] = g.color565(255, 64, 64);   // rouge
  COULEURS_JOUEURS[1] = g.color565(64, 160, 255);  // bleu
  COULEURS_JOUEURS[2] = g.color565(64, 255, 64);   // vert
  COULEURS_JOUEURS[3] = g.color565(255, 208, 0);   // jaune
}

// Événements reçus depuis l'image précédente
void traiterEntrees() {
  noyau::Evenement e;
  while (entrees.prochain(e)) {
    Serial.printf("Evenement : %s (joueur %u)\n", noyau::Entrees::nom(e.type), e.joueur);
    if (e.joueur >= 1 && e.joueur <= noyau::Reseau::MAX_JOUEURS) {
      derniereCommande[e.joueur] = noyau::Entrees::nom(e.type);
      char texte[64];
      if (e.type == noyau::TypeEvenement::De) {
        valeurDe = 1 + esp_random() % 6;
        joueurDe = e.joueur;
        reseau.deTous(valeurDe);  // tous les téléphones animent le dé
        snprintf(texte, sizeof(texte), "Joueur %u a fait %u", e.joueur, valeurDe);
      } else {
        snprintf(texte, sizeof(texte), "Joueur %u : %s", e.joueur, noyau::Entrees::nom(e.type));
      }
      reseau.texteTous(texte);
    }
    if (e.type == noyau::TypeEvenement::Bouton) {
      nbBoutons++;
      if (nbSons > 0) {
        char chemin[LONGUEUR_NOM + 8];
        snprintf(chemin, sizeof(chemin), "%s/%s", DOSSIER_SONS, sons[prochainSon]);
        strlcpy(nomEnCours, sons[prochainSon], sizeof(nomEnCours));
        audio.jouer(chemin);
        Serial.printf("Audio : lecture de %s\n", chemin);
        prochainSon = (prochainSon + 1) % nbSons;
      }
    }
    if (e.type == noyau::TypeEvenement::Secousse) {
      nbSecousses++;
      if (sonSecousse.donnees) {
        strlcpy(nomEnCours, "SECOUSSE", sizeof(nomEnCours));
        audio.jouer(sonSecousse);
      }
    }
  }
}

// Vu-mètre horizontal entre -80 et -10 dBFS : vert, puis jaune, puis rouge
void dessinerNiveau(int16_t y, const char* nom, float db) {
  auto& g = ecran.gfx();
  constexpr int16_t X = 34, L = 88, H = 6;
  int16_t n = (int16_t)((db + 80.0f) * L / 70.0f);
  n = n < 0 ? 0 : (n > L ? L : n);
  g.setTextColor(BLANC);
  g.setCursor(4, y);
  g.print(nom);
  g.drawRect(X - 1, y - 1, L + 2, H + 2, GRIS);
  if (n > 0) g.fillRect(X, y, n, H, n > L * 6 / 7 ? ROUGE : (n > L * 4 / 7 ? JAUNE : VERT));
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
  g.setCursor(37, 4);
  g.print("PIXEL LED");
  g.setTextColor(strncmp(etatSD, "SD OK", 5) == 0 ? VERT : ROUGE);
  g.setCursor(4, 14);
  g.print(etatSD);
  g.setTextColor(BLANC);
  g.setCursor(4, 24);
  g.printf("BOOT %lu  SECOUSSE %lu", (unsigned long)nbBoutons, (unsigned long)nbSecousses);

  // Zone audio : son en cours (nom + progression) ou niveau des micros
  g.drawFastHLine(4, 34, noyau::Ecran::LARGEUR - 8, GRIS);
  g.setTextColor(audio.hautParleurOk() && audio.microsOk() ? VERT : ROUGE);
  g.setCursor(4, 38);
  g.printf("HP %s  MICROS %s", audio.hautParleurOk() ? "OK" : "--", audio.microsOk() ? "OK" : "--");
  if (audio.enLecture()) {
    char court[21];
    strlcpy(court, nomEnCours, sizeof(court));  // 20 caractères tiennent sur une ligne
    g.setTextColor(JAUNE);
    g.setCursor(4, 49);
    g.print(court);
    const int16_t largeur = (int16_t)(audio.progression() * 118);
    g.drawRect(4, 60, 120, 8, GRIS);
    if (largeur > 0) g.fillRect(5, 61, largeur > 118 ? 118 : largeur, 6, CYAN);
  } else {
    float gauche, droite;
    audio.niveaux(gauche, droite);
    dessinerNiveau(49, "MIC1", audio.enEcoute() ? gauche : calculs::DBFS_MIN);
    dessinerNiveau(61, "MIC2", audio.enEcoute() ? droite : calculs::DBFS_MIN);
  }

  // Joueurs : pastille de couleur (pleine = connecté), dernière commande
  g.drawFastHLine(4, 72, noyau::Ecran::LARGEUR - 8, GRIS);
  for (uint8_t j = 1; j <= noyau::Reseau::MAX_JOUEURS; j++) {
    const int16_t y = 66 + 10 * j;
    const uint16_t couleur = COULEURS_JOUEURS[j - 1];
    const bool present = reseau.connecte(j);
    if (present) {
      g.fillRect(4, y, 7, 7, couleur);
    } else {
      g.drawRect(4, y, 7, 7, couleur);
    }
    g.setTextColor(present ? BLANC : GRIS);
    g.setCursor(14, y);
    g.printf("J%u %s", j, present ? (derniereCommande[j] ? derniereCommande[j] : "connecte") : "--");
  }
  // Dernière ligne : inclinaison (roulis / tangage, en degrés) et dernier dé
  g.setCursor(4, 118);
  if (incl.valide) {
    g.setTextColor(CYAN);
    g.printf("INCL %ld/%ld", lroundf(incl.roulis), lroundf(incl.tangage));
  } else {
    g.setTextColor(ROUGE);
    g.print("INCL ...");  // pas d'accéléromètre, ou recalibrage en cours
  }
  if (valeurDe) {
    g.setTextColor(COULEURS_JOUEURS[joueurDe - 1]);
    g.setCursor(94, 118);
    g.printf("DE %u", valeurDe);
  }
  dureeDessin += micros() - t0;
  ecran.afficher();

  nbImages++;
  const uint32_t maintenant = millis();
  if (maintenant - debutMesure >= 2000) {
    float gauche, droite;
    audio.niveaux(gauche, droite);
    Serial.printf("%.1f images/s, dessin %.1f ms | roulis %.1f, tangage %.1f | audio %s, MIC1 %.1f, MIC2 %.1f dBFS | %u joueur(s) | ",
                  nbImages * 1000.0f / (maintenant - debutMesure), dureeDessin / 1000.0f / nbImages, incl.roulis,
                  incl.tangage, audio.enLecture() ? "lecture" : (audio.enEcoute() ? "ecoute" : "repos"), gauche,
                  droite, reseau.nombreConnectes());
    afficherMemoire();
    reseau.entretien();
    debutMesure = maintenant;
    nbImages = 0;
    dureeDessin = 0;
  }
}
