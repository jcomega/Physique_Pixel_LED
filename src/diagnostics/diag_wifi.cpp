// Diagnostic Wi-Fi : manette web sur téléphone + écran 128x128 + carte microSD en même temps.
// La carte crée son propre réseau Wi-Fi (point d'accès) : se connecter au réseau
// WIFI_NOM avec le mot de passe WIFI_MDP, puis ouvrir http://192.168.4.1 dans le navigateur.
// La page web envoie les commandes par WebSocket (flèches, Valider, Lancer le dé) ;
// la carte répond (numéro du téléphone, résultat du dé, textes d'indication).
// Écran : plateau 8x8 (cases de 16 px), curseur clignotant, cases validées colorées
// à la couleur du téléphone, dé affiché 2 s, quelques balles pour juger la fluidité.
// Port série, chaque seconde : images/s, mémoire interne libre (et minimum), PSRAM libre,
// nombre de téléphones connectés, résultat du test SD (écriture + relecture toutes les 2 s).
// Ordre de démarrage : SD, puis écran, puis Wi-Fi (la SD doit être montée avant l'écran).
#include <Arduino.h>
#include <AsyncTCP.h>
#include <ESP32-HUB75-MatrixPanel-I2S-DMA.h>
#include <ESPAsyncWebServer.h>
#include <FS.h>
#include <SD_MMC.h>
#include <WiFi.h>

#include <ESP32-HUB75-VirtualMatrixPanel_T.hpp>

#include "board_pins.h"
#include "calculs.h"

// ----- Réglages -----
const char* const WIFI_NOM = "PixelLED";
const char* const WIFI_MDP = "pixelled123";  // 8 caractères minimum

constexpr uint16_t PANNEAU_L = 128;
constexpr uint16_t PANNEAU_H = 64;
constexpr uint16_t RANGEES = 2;
constexpr uint16_t COLONNES = 1;
constexpr uint8_t LUMINOSITE = 128;

constexpr int CASES = 8;      // plateau 8x8
constexpr int TAILLE_CASE = 16;  // 8 x 16 = 128 px
constexpr int NB_BALLES = 10;
constexpr uint32_t DUREE_DE_MS = 2000;  // durée d'affichage du dé à l'écran

constexpr uint32_t PERIODE_SD_MS = 2000;
const char* const FICHIER_SD = "/wifi.txt";

// ----- Écran (configuration validée dans diag_ecran_128) -----
using Ecran = VirtualMatrixPanel_T<CHAIN_BOTTOM_RIGHT_UP_ZZ>;
MatrixPanel_I2S_DMA* dma = nullptr;
Ecran* ecran = nullptr;

uint16_t BLANC, NOIR, GRIS, VERT, ROUGE;
uint16_t COULEURS_TEL[4];  // une couleur par téléphone (selon son numéro)

// ----- Serveur web + WebSocket -----
AsyncWebServer serveur(80);
AsyncWebSocket ws("/ws");

// Commandes reçues du téléphone (tâche réseau) et transmises à la boucle de rendu par une file
enum class Cmd : uint8_t { Connexion, Deconnexion, Haut, Bas, Gauche, Droite, Valider, De };
struct Commande {
  uint32_t client;  // numéro du téléphone (attribué par la bibliothèque, 1, 2, 3...)
  Cmd cmd;
};
QueueHandle_t fileCommandes = nullptr;

// ----- État du plateau (modifié uniquement dans la boucle de rendu) -----
int curseurX = 0, curseurY = 0;
uint32_t dernierClient = 0;  // téléphone qui a bougé le curseur en dernier
uint16_t cases[CASES][CASES];  // 0 = vide, sinon couleur du téléphone qui a validé
int valeurDe = 0;
uint32_t finAffichageDe = 0;

calculs::Balle balles[NB_BALLES];

// ----- Carte microSD -----
bool sdMontee = false;
uint32_t sdReussis = 0, sdEchecs = 0, sdDureeMaxMs = 0;

// Page web de la manette (stockée dans le programme)
const char PAGE[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="fr"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,user-scalable=no">
<title>PixelLED</title>
<style>
body{margin:0;font-family:sans-serif;background:#111;color:#eee;text-align:center;
 user-select:none;-webkit-user-select:none}
h1{font-size:1.3em;margin:.5em}
#etat{color:#f66}#etat.ok{color:#6f6}
.pad{display:grid;grid-template-columns:repeat(3,84px);grid-template-rows:repeat(3,84px);
 gap:8px;justify-content:center;margin:1em auto}
button{font-size:2em;border:0;border-radius:12px;background:#335;color:#fff;touch-action:manipulation}
button:active{background:#66c}
.v{background:#383;font-size:1em}
.large{display:block;width:268px;height:64px;margin:.5em auto;font-size:1.3em}
#de{font-size:4em;min-height:1.2em}
#msg{min-height:2.5em;margin:.5em;padding:.5em;background:#222;border-radius:8px}
</style></head><body>
<h1>PixelLED <span id="moi"></span></h1>
<div id="etat">Déconnecté</div>
<div class="pad">
<span></span><button data-c="H">▲</button><span></span>
<button data-c="G">◀</button><button class="v" data-c="V">Valider</button><button data-c="D">▶</button>
<span></span><button data-c="B">▼</button><span></span>
</div>
<button class="large" data-c="DE">🎲 Lancer le dé</button>
<div id="de"></div>
<div id="msg"></div>
<script>
const etat=document.getElementById('etat'),moi=document.getElementById('moi'),
 de=document.getElementById('de'),msg=document.getElementById('msg');
const faces='⚀⚁⚂⚃⚄⚅';
let ws;
function connecter(){
 ws=new WebSocket('ws://'+location.host+'/ws');
 ws.onopen=()=>{etat.textContent='Connecté';etat.className='ok';};
 ws.onclose=()=>{etat.textContent='Déconnecté, nouvelle tentative…';etat.className='';
  setTimeout(connecter,1000);};
 ws.onmessage=e=>{
  const i=e.data.indexOf(':'),type=e.data.slice(0,i),val=e.data.slice(i+1);
  if(type==='id')moi.textContent='– téléphone '+val;
  else if(type==='de')animerDe(+val);
  else if(type==='msg')msg.textContent=val;
 };
}
function animerDe(v){
 let n=0;
 const t=setInterval(()=>{
  de.textContent=faces[Math.floor(Math.random()*6)];
  if(++n>8){clearInterval(t);de.textContent=faces[v-1]+' '+v;}
 },60);
}
document.querySelectorAll('button').forEach(b=>b.addEventListener('click',()=>{
 if(ws&&ws.readyState===1)ws.send(b.dataset.c);
}));
connecter();
</script></body></html>)rawliteral";

// ===== Carte microSD (repris de diag_ecran_128) =====
bool monterSD() {
  if (!SD_MMC.setPins(PIN_SD_CLK, PIN_SD_CMD, PIN_SD_D0)) {
    Serial.println("SD : ECHEC setPins");
    return false;
  }
  if (!SD_MMC.begin("/sdcard", true, false)) {  // mode 1 bit, sans formatage
    Serial.println("SD : ECHEC du montage (carte absente ou mal enfoncee ?)");
    return false;
  }
  Serial.printf("SD : montee (%llu Mo)\n", SD_MMC.cardSize() / (1024ULL * 1024ULL));
  return true;
}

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

// ===== WebSocket : appelé par la tâche réseau, ne fait que remplir la file =====
void envoyerCommande(uint32_t client, Cmd cmd) {
  const Commande c{client, cmd};
  xQueueSend(fileCommandes, &c, 0);  // file pleine : la commande est perdue (sans attendre)
}

void surEvenementWs(AsyncWebSocket*, AsyncWebSocketClient* client, AwsEventType type, void* arg,
                    uint8_t* data, size_t len) {
  if (type == WS_EVT_CONNECT) {
    envoyerCommande(client->id(), Cmd::Connexion);
  } else if (type == WS_EVT_DISCONNECT) {
    envoyerCommande(client->id(), Cmd::Deconnexion);
  } else if (type == WS_EVT_DATA) {
    const AwsFrameInfo* info = static_cast<AwsFrameInfo*>(arg);
    // Messages courts en un seul morceau uniquement
    if (!info->final || info->index != 0 || info->len != len || info->opcode != WS_TEXT) return;
    auto est = [&](const char* mot) { return len == strlen(mot) && memcmp(data, mot, len) == 0; };
    if (est("H")) envoyerCommande(client->id(), Cmd::Haut);
    else if (est("B")) envoyerCommande(client->id(), Cmd::Bas);
    else if (est("G")) envoyerCommande(client->id(), Cmd::Gauche);
    else if (est("D")) envoyerCommande(client->id(), Cmd::Droite);
    else if (est("V")) envoyerCommande(client->id(), Cmd::Valider);
    else if (est("DE")) envoyerCommande(client->id(), Cmd::De);
  }
}

uint16_t couleurTelephone(uint32_t client) { return COULEURS_TEL[(client - 1) % 4]; }

// ===== Traitement d'une commande dans la boucle de rendu =====
void traiterCommande(const Commande& c) {
  char texte[80];
  const unsigned long tel = c.client;
  switch (c.cmd) {
    case Cmd::Connexion:
      snprintf(texte, sizeof(texte), "id:%lu", tel);
      ws.text(c.client, texte);  // le téléphone apprend son numéro
      snprintf(texte, sizeof(texte), "msg:Téléphone %lu connecté", tel);
      break;
    case Cmd::Deconnexion:
      snprintf(texte, sizeof(texte), "msg:Téléphone %lu déconnecté", tel);
      break;
    case Cmd::Haut:
    case Cmd::Bas:
    case Cmd::Gauche:
    case Cmd::Droite:
      if (c.cmd == Cmd::Haut && curseurY > 0) curseurY--;
      if (c.cmd == Cmd::Bas && curseurY < CASES - 1) curseurY++;
      if (c.cmd == Cmd::Gauche && curseurX > 0) curseurX--;
      if (c.cmd == Cmd::Droite && curseurX < CASES - 1) curseurX++;
      dernierClient = c.client;
      snprintf(texte, sizeof(texte), "msg:Téléphone %lu : curseur en %c%d", tel, 'A' + curseurX, curseurY + 1);
      break;
    case Cmd::Valider: {
      uint16_t& caseChoisie = cases[curseurY][curseurX];
      caseChoisie = caseChoisie ? 0 : couleurTelephone(c.client);  // valider à nouveau = effacer
      snprintf(texte, sizeof(texte), "msg:Téléphone %lu : case %c%d %s", tel, 'A' + curseurX, curseurY + 1,
               caseChoisie ? "validée" : "effacée");
      break;
    }
    case Cmd::De:
      valeurDe = 1 + esp_random() % 6;
      finAffichageDe = millis() + DUREE_DE_MS;
      snprintf(texte, sizeof(texte), "de:%d", valeurDe);
      ws.textAll(texte);  // tous les téléphones animent le dé
      snprintf(texte, sizeof(texte), "msg:Téléphone %lu a fait %d", tel, valeurDe);
      break;
  }
  Serial.printf("Commande : %s\n", texte + 4);
  ws.textAll(texte);
}

// ===== Dessin =====
void dessiner() {
  dma->clearScreen();

  // Cases validées
  for (int y = 0; y < CASES; y++) {
    for (int x = 0; x < CASES; x++) {
      if (cases[y][x]) ecran->fillRect(x * TAILLE_CASE + 1, y * TAILLE_CASE + 1, TAILLE_CASE - 1, TAILLE_CASE - 1, cases[y][x]);
    }
  }

  // Grille
  for (int k = 0; k < CASES; k++) {
    ecran->drawFastVLine(k * TAILLE_CASE, 0, 128, GRIS);
    ecran->drawFastHLine(0, k * TAILLE_CASE, 128, GRIS);
  }
  ecran->drawFastVLine(127, 0, 128, GRIS);
  ecran->drawFastHLine(0, 127, 128, GRIS);

  // Curseur clignotant (couleur du dernier téléphone qui l'a bougé)
  if ((millis() / 250) % 2 == 0) {
    const uint16_t c = dernierClient ? couleurTelephone(dernierClient) : BLANC;
    ecran->drawRect(curseurX * TAILLE_CASE, curseurY * TAILLE_CASE, TAILLE_CASE + 1, TAILLE_CASE + 1, BLANC);
    ecran->drawRect(curseurX * TAILLE_CASE + 1, curseurY * TAILLE_CASE + 1, TAILLE_CASE - 1, TAILLE_CASE - 1, c);
  }

  // Balles
  for (calculs::Balle& b : balles) {
    calculs::avancerBalle(b, 1, 1, 126, 126);
    ecran->fillCircle(lroundf(b.x), lroundf(b.y), b.r, BLANC);
  }

  // Dé, affiché 2 s au centre
  if (valeurDe && (int32_t)(finAffichageDe - millis()) > 0) {
    ecran->fillRoundRect(40, 40, 48, 48, 6, BLANC);
    ecran->setTextSize(4);
    ecran->setTextColor(NOIR);
    ecran->setCursor(53, 49);
    ecran->print(valeurDe);
  }

  // Ligne d'état en haut : téléphones connectés et SD
  static char etat[24];
  snprintf(etat, sizeof(etat), "TEL %u SD %s", (unsigned)ws.count(),
           !sdMontee ? "ABS" : (sdEchecs ? "ECHEC" : "OK"));
  ecran->setTextSize(1);
  ecran->setTextColor(sdMontee && !sdEchecs ? VERT : ROUGE, NOIR);
  ecran->setCursor(2, 2);
  ecran->print(etat);
}

void afficherMemoire(const char* etape) {
  Serial.printf("[%s] memoire interne libre %u o (min %u o), PSRAM libre %u o\n", etape,
                (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
                (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println("=== Diagnostic Wi-Fi : manette web + ecran + SD ===");
  afficherMemoire("depart");

  // 1. SD avant l'écran (validé)
  sdMontee = monterSD();

  // 2. Écran (avec une profondeur de couleur réduite, voir plus bas)
  HUB75_I2S_CFG::i2s_pins pins = {HUB75_R1, HUB75_G1,  HUB75_B1, HUB75_R2, HUB75_G2,
                                  HUB75_B2, HUB75_A,   HUB75_B,  HUB75_C,  HUB75_D,
                                  HUB75_E,  HUB75_LAT, HUB75_OE, HUB75_CLK};  // ordre imposé
  auto cfg = Ecran::makeDMAConfig(PANNEAU_L, PANNEAU_H, RANGEES, COLONNES, pins);
  cfg.clkphase = false;
  cfg.driver = HUB75_I2S_CFG::FM6126A;
  cfg.double_buff = true;
  cfg.min_refresh_rate = 120;
#if defined(SPIRAM_DMA_BUFFER)
  // Environnement diag_wifi_psram : tampons DMA en PSRAM, la mémoire interne n'est plus
  // limitante : couleur sur 8 bits (retenue le 2026-12-06, dégradés meilleurs ; ~40 images/s).
  // Repli possible : 6 bits ici (~46 images/s)
  cfg.setPixelColorDepthBits(8);
#else
  // Couleur sur 6 bits par composante au lieu de 8 : tampons DMA de 2 x 98 Ko au lieu de
  // 2 x 131 Ko en mémoire interne, sinon il ne reste que ~34 Ko et le Wi-Fi ne démarre pas
  cfg.setPixelColorDepthBits(6);
#endif
  dma = new MatrixPanel_I2S_DMA(cfg);
  if (!dma->begin()) {
    Serial.println("ECHEC init HUB75");
    while (true) delay(1000);
  }
  dma->setBrightness8(LUMINOSITE);
  ecran = new Ecran(*dma, cfg);
  afficherMemoire("apres ecran");

  BLANC = ecran->color565(255, 255, 255);
  NOIR = 0;
  GRIS = ecran->color565(50, 50, 50);
  VERT = ecran->color565(0, 255, 0);
  ROUGE = ecran->color565(255, 0, 0);
  COULEURS_TEL[0] = ecran->color565(255, 40, 40);   // téléphone 1 : rouge
  COULEURS_TEL[1] = ecran->color565(40, 80, 255);   // téléphone 2 : bleu
  COULEURS_TEL[2] = ecran->color565(40, 255, 40);   // téléphone 3 : vert
  COULEURS_TEL[3] = ecran->color565(255, 200, 0);   // téléphone 4 : jaune

  randomSeed(esp_random());
  for (calculs::Balle& b : balles) {
    b.r = 1;
    b.x = random(10, 118);
    b.y = random(10, 118);
    const float angle = random(360) * PI / 180.0f;
    b.vx = 2.0f * cosf(angle);
    b.vy = 2.0f * sinf(angle);
  }

  // 3. Wi-Fi en point d'accès + serveur web
  fileCommandes = xQueueCreate(32, sizeof(Commande));
  WiFi.mode(WIFI_AP);
  if (!WiFi.softAP(WIFI_NOM, WIFI_MDP)) {
    Serial.println("ECHEC du point d'acces Wi-Fi");
    while (true) delay(1000);
  }
  WiFi.setSleep(false);  // pas de mise en veille du Wi-Fi : moins de latence
  ws.onEvent(surEvenementWs);
  serveur.addHandler(&ws);
  serveur.on("/", HTTP_GET, [](AsyncWebServerRequest* r) { r->send(200, "text/html; charset=utf-8", PAGE); });
  serveur.begin();
  Serial.printf("Wi-Fi : reseau \"%s\" (mot de passe \"%s\"), ouvrir http://%s\n", WIFI_NOM, WIFI_MDP,
                WiFi.softAPIP().toString().c_str());
  afficherMemoire("apres Wi-Fi");
}

void loop() {
  // Pas d'attente : flipDMABuffer() cale la boucle sur le rafraîchissement de l'écran
  static uint32_t debutMesure = 0, nbImages = 0, prochainSD = 0;
  const uint32_t maintenant = millis();

  // Commandes reçues des téléphones depuis l'image précédente
  Commande c;
  while (xQueueReceive(fileCommandes, &c, 0) == pdTRUE) traiterCommande(c);

  dessiner();
  dma->flipDMABuffer();

  // Test SD pendant que l'écran et le Wi-Fi tournent
  if (sdMontee && (int32_t)(maintenant - prochainSD) >= 0) {
    prochainSD = maintenant + PERIODE_SD_MS;
    const uint32_t debutSD = millis();
    const bool ok = testerSD(sdReussis + sdEchecs);
    const uint32_t dureeSD = millis() - debutSD;
    if (dureeSD > sdDureeMaxMs) sdDureeMaxMs = dureeSD;
    ok ? sdReussis++ : sdEchecs++;
  }

  // Bilan chaque seconde
  nbImages++;
  if (maintenant - debutMesure >= 1000) {
    Serial.printf("%.1f images/s | %u tel. | interne libre %u o (min %u o) | PSRAM libre %u o | SD %lu OK, %lu echec(s), max %lu ms\n",
                  nbImages * 1000.0f / (maintenant - debutMesure), (unsigned)ws.count(),
                  (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                  (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
                  (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM), (unsigned long)sdReussis,
                  (unsigned long)sdEchecs, (unsigned long)sdDureeMaxMs);
    ws.cleanupClients();  // libère les connexions fermées
    debutMesure = maintenant;
    nbImages = 0;
  }
}
