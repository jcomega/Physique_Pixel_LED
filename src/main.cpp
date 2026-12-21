// Programme principal (environnement "pixel") : démarre le matériel une fois, puis enchaîne
// menu -> jeu -> menu (PLAN § 1).
// Démarrage : SD (AVANT l'écran), écran, arène de 8 Mo en PSRAM, entrées (accéléromètre +
// BOOT, cœur 0), audio (cœur 0), Wi-Fi (point d'accès PixelLED / pixelled123, page des
// manettes sur http://192.168.4.1, envoyée dans LittleFS : voir README).
// Menu : un jeu à la fois (icône + nom lus sur la SD dans /jeux/<id>/), ◀ ▶ et Valider sur
// les téléphones. Retour au menu : bouton « Menu » d'un téléphone (avec confirmation).
// Les jeux sont dans src/jeux/ (registre.cpp = liste du menu).
// Port série : événements, jeu lancé / quitté ; toutes les 2 s images/s, image la plus longue et images
// de plus de 33 ms, calcul du jeu (moyen et max), dessin, bascule, mémoire.
#include <Arduino.h>

#include "arene.h"
#include "audio.h"
#include "board_pins.h"
#include "ecran.h"
#include "entrees.h"
#include "jeu.h"
#include "jeux/registre.h"
#include "memoire_reglages.h"
#include "menu.h"
#include "mise_a_jour.h"
#include "reseau.h"
#include "sons.h"
#include "stockage.h"
#include "journal.h"

constexpr size_t TAILLE_ARENE = 8 * 1024 * 1024;  // 8 Mo de PSRAM pour les jeux
// Mot de passe des mises à jour et de l'envoi de fichiers par le Wi-Fi (secrets.ini, voir platformio.ini)
#ifndef OTA_MDP
#define OTA_MDP ""  // secrets.ini absent : pas de mise à jour ni d'envoi par le Wi-Fi
#endif
const char* const WIFI_NOM = "PixelLED";
const char* const WIFI_MDP = "pixelled123";  // 8 caractères minimum

noyau::Stockage stockage;
noyau::Ecran ecran;
noyau::Arene arene;
noyau::Entrees entrees;
noyau::Audio audio;
noyau::Reseau reseau;
noyau::MiseAJour miseAJour;  // par le Wi-Fi depuis le Mac (pio run -e pixel_ota -t upload)
noyau::Menu menu;
reglages::Reglages reglagesGeneraux;  // lus dans la NVS au démarrage, modifiés par l'écran Réglages
noyau::Contexte contexte{&ecran, &entrees, &audio, &stockage, &arene, &reseau, &reglagesGeneraux};

noyau::Jeu* jeu = nullptr;  // nullptr = menu affiché
noyau::Son sonFlecheMenu;   // sons::FLECHE, chargé dans l'arène à chaque retour au menu
int indiceJeu = -1;

void afficherMemoire() {
  noyau::journal.printf("Memoire interne libre %u o (min %u o), PSRAM libre %u o, arene %u o (pic %u o)\n",
                (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
                (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM), (unsigned)arene.utilise(),
                (unsigned)arene.pic());
}

// ----- Menu <-> jeu -----
void entrerMenu() {
  stockage.dossierJeu("");
  arene.vider();  // noms et icônes du menu rechargés dans l'arène
  menu.preparer(JEUX, NB_JEUX, stockage, arene, reseau);
  noyau::sons::charger(stockage, arene, noyau::sons::FLECHE, sonFlecheMenu);
  reseau.fichiers().autoriser(true);  // envoi de fichiers depuis le Mac : au menu seulement
  noyau::journal.println("Menu");
}

void lancerJeu(int indice) {
  const noyau::DescriptionJeu& description = JEUX[indice];
  reseau.fichiers().autoriser(false);  // pas d'écriture lente sur la SD pendant une partie
  menu.memoriser(indice);
  char dossier[48];
  snprintf(dossier, sizeof(dossier), "/jeux/%s", description.id);
  char texte[64];
  snprintf(texte, sizeof(texte), "Jeu : %s", menu.nom(indice));

  audio.arreter();  // le son du menu est dans l'arène, qui va être réutilisée
  if (stockage.estMontee()) audio.jouer(noyau::sons::VALIDER);  // en flux depuis la SD, pas depuis l'arène
  arene.vider();  // le jeu remplace le menu dans l'arène
  stockage.dossierJeu(dossier);
  jeu = description.fabriquer(arene);
  if (!jeu) {
    noyau::journal.printf("Jeu %s : ECHEC (arene pleine)\n", description.id);
    entrerMenu();
    return;
  }
  indiceJeu = indice;
  reseau.texteTous(texte);
  jeu->init(contexte);
  noyau::journal.printf("Jeu %s lance\n", description.id);
  afficherMemoire();
}

void quitterJeu() {
  noyau::journal.printf("Jeu %s quitte\n", JEUX[indiceJeu].id);
  jeu->fin();
  jeu->~Jeu();  // construit dans l'arène : destructeur appelé à la main, mémoire rendue par vider()
  jeu = nullptr;
  indiceJeu = -1;
  entrerMenu();
}

// ----- Démarrage -----
void setup() {
  Serial.begin(115200);
  delay(1000);
  noyau::journal.demarrer();  // messages aussi gardés pour le Wi-Fi (lus avec : nc pixelled.local 23)
  noyau::journal.printf("=== Pixel LED (ecran %u bits, tampons en %s), compile le %s a %s ===\n",
                        noyau::Ecran::COULEUR_BITS, noyau::Ecran::TAMPONS_EN_PSRAM ? "PSRAM" : "memoire interne",
                        __DATE__, __TIME__);

  // La SD doit être montée AVANT l'écran ; sans carte, le programme continue
  if (stockage.monter(PIN_SD_CLK, PIN_SD_CMD, PIN_SD_D0)) {
    noyau::journal.printf("SD : montee, %u Go\n", (unsigned)((stockage.tailleCarte() + 500000000ULL) / 1000000000ULL));
  } else {
    noyau::journal.println("SD : absente ou illisible (le programme continue sans)");
  }

  noyau::chargerReglages(reglagesGeneraux);
  noyau::journal.printf("Reglages : luminosite %u, volume %u, sensibilite %.1f, secousse %.2f g\n",
                reglagesGeneraux.luminosite(), reglagesGeneraux.volume(), reglagesGeneraux.sensibilite(),
                reglagesGeneraux.seuilSecousse());

  const HUB75_I2S_CFG::i2s_pins broches = {HUB75_R1, HUB75_G1,  HUB75_B1, HUB75_R2, HUB75_G2,
                                           HUB75_B2, HUB75_A,   HUB75_B,  HUB75_C,  HUB75_D,
                                           HUB75_E,  HUB75_LAT, HUB75_OE, HUB75_CLK};  // ordre imposé
  if (!ecran.demarrer(broches, reglagesGeneraux.luminosite())) {
    noyau::journal.println("ECHEC du demarrage de l'ecran");
    while (true) delay(1000);
  }

  arene.initialiser(heap_caps_malloc(TAILLE_ARENE, MALLOC_CAP_SPIRAM), TAILLE_ARENE);  // une seule fois
  noyau::journal.printf("Arene : %s\n", arene.estPrete() ? "8 Mo reserves en PSRAM" : "ECHEC");

  const bool entreesOk = entrees.demarrer(PIN_I2C_SDA, PIN_I2C_SCL, PIN_BTN_BOOT);
  noyau::journal.printf("Entrees : %s, accelerometre %s\n", entreesOk ? "demarrees" : "ECHEC",
                entrees.accelerometreOk() ? "OK" : "ABSENT");

  entrees.seuilSecousse(reglagesGeneraux.seuilSecousse());

  // Audio après les entrées (Wire démarré)
  const noyau::BrochesAudio brochesAudio = {PIN_I2S_MCLK, PIN_I2S_BCLK, PIN_I2S_WS,
                                            PIN_I2S_DOUT, PIN_I2S_DIN,  PIN_PA_EN};
  const bool audioOk = audio.demarrer(brochesAudio, ADDR_ES8311, ADDR_ES7210, stockage, reglagesGeneraux.volume());
  noyau::journal.printf("Audio : %s, haut-parleur %s, micros %s\n", audioOk ? "demarre" : "ECHEC",
                audio.hautParleurOk() ? "OK" : "ECHEC", audio.microsOk() ? "OK" : "ECHEC");

  const bool wifiOk = reseau.demarrer(WIFI_NOM, WIFI_MDP, entrees, OTA_MDP);
  noyau::journal.printf("Reseau : Wi-Fi %s (%s / %s), http://%s, page %s\n", wifiOk ? "demarre" : "ECHEC", WIFI_NOM,
                WIFI_MDP, reseau.adresse().toString().c_str(), reseau.pageOk() ? "OK" : "ABSENTE (voir README)");
  noyau::journal.ecouter(23);
  miseAJour.demarrer(OTA_MDP, ecran, audio);

  noyau::journal.printf("%u jeu(x) compile(s)\n", (unsigned)NB_JEUX);
  entrerMenu();
  afficherMemoire();
}

// ----- Boucle : événements, logique, dessin -----
void loop() {
  static uint32_t precedent = millis(), debutMesure = 0, nbImages = 0, dureeDessin = 0, dureeBascule = 0;
  static uint32_t dureeCalcul = 0, calculMax = 0;  // jeu->actualiser() (µs)
  const uint32_t maintenant = millis();
  const uint32_t dt = maintenant - precedent;
  // Saccades : image la plus longue et images de plus de 33 ms (moins de 30 images/s) sur la période
  static uint32_t imageMax = 0, nbLentes = 0;
  if (debutMesure) {
    if (dt > imageMax) imageMax = dt;
    if (dt > 33) nbLentes++;
  }
  precedent = maintenant;

  miseAJour.entretien();  // le Mac propose-t-il un nouveau programme ?

  noyau::Evenement e;
  while (entrees.prochain(e)) {
    noyau::journal.printf("Evenement : %s (joueur %u)\n", noyau::Entrees::nom(e.type), e.joueur);
    if (e.type == noyau::TypeEvenement::Menu) {
      if (jeu) quitterJeu();  // demandé (et confirmé) depuis un téléphone
    } else if (jeu) {
      jeu->evenement(e);
    } else {
      const int choix = menu.evenement(e);
      if (e.type == noyau::TypeEvenement::Gauche || e.type == noyau::TypeEvenement::Droite ||
          e.type == noyau::TypeEvenement::Haut || e.type == noyau::TypeEvenement::Bas) {
        noyau::sons::jouer(audio, sonFlecheMenu);
      }
      if (choix >= 0) lancerJeu(choix);
    }
  }
  if (jeu) {
    const uint32_t tc = micros();
    jeu->actualiser(dt);
    const uint32_t calcul = micros() - tc;
    dureeCalcul += calcul;
    if (calcul > calculMax) calculMax = calcul;
    if (jeu->veutQuitter()) quitterJeu();
  }

  const uint32_t t0 = micros();
  if (!jeu || !jeu->pleinEcran()) ecran.effacer();  // inutile si le jeu redessine tout
  if (jeu) {
    jeu->dessiner();
  } else {
    menu.dessiner(ecran);
  }
  const uint32_t t1 = micros();
  dureeDessin += t1 - t0;
  ecran.afficher();
  dureeBascule += micros() - t1;

  nbImages++;
  if (maintenant - debutMesure >= 2000) {
    const noyau::Inclinaison incl = entrees.inclinaison();
    noyau::journal.printf("[%s] %.1f images/s, max %lu ms, %lu > 33 ms, calcul %.1f ms (max %.1f), dessin %.1f ms, bascule %.1f ms | roulis %.1f, tangage %.1f | %u joueur(s) | ",
                  jeu ? JEUX[indiceJeu].id : "menu", nbImages * 1000.0f / (maintenant - debutMesure),
                  (unsigned long)imageMax, (unsigned long)nbLentes, dureeCalcul / 1000.0f / nbImages, calculMax / 1000.0f,
                  dureeDessin / 1000.0f / nbImages, dureeBascule / 1000.0f / nbImages, incl.roulis,
                  incl.tangage, reseau.nombreConnectes());
    afficherMemoire();
    reseau.entretien();
    debutMesure = maintenant;
    nbImages = 0;
    dureeDessin = 0;
    dureeBascule = 0;
    imageMax = nbLentes = dureeCalcul = calculMax = 0;
  }
}
