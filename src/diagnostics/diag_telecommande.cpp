// Diagnostic télécommande CyberBrick : réception ESP-NOW des trames de telecommande/pixelled.py.
// Station Wi-Fi sans connexion sur le canal CANAL (le même que la télécommande), rien d'autre
// (ni écran, ni SD, ni point d'accès : la cohabitation viendra à l'étape 3).
// Port série, une ligne par seconde : trames reçues / perdues, signal (RSSI), adresse de la
// télécommande, puis min..max de la seconde pour les 5 axes centrés et l'interrupteur brut,
// bouton = 1 s'il a été appuyé pendant la seconde (rien n'échappe entre deux lignes).
#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>

namespace {
constexpr uint8_t CANAL = 1;
constexpr size_t TAILLE_TRAME = 17;

// Dernière trame et compteurs, remplis par le rappel ESP-NOW (tâche Wi-Fi)
portMUX_TYPE verrou = portMUX_INITIALIZER_UNLOCKED;
struct Etat {
  uint8_t adresse[6] = {};
  int8_t rssi = 0;
  uint8_t numero = 0;
  int16_t mini[6] = {}, maxi[6] = {};  // 5 axes puis interrupteur, sur la seconde
  uint8_t boutons = 0;                 // OU des trames de la seconde
  uint32_t recues = 0, perdues = 0, refusees = 0;
  bool premiere = true;
} etat;

int16_t lire16(const uint8_t* p) { return (int16_t)(p[0] | (p[1] << 8)); }

void recevoir(const esp_now_recv_info_t* info, const uint8_t* donnees, int taille) {
  portENTER_CRITICAL(&verrou);
  if (taille != (int)TAILLE_TRAME || donnees[0] != 'P' || donnees[1] != 'X' || donnees[2] != 1) {
    etat.refusees++;
    portEXIT_CRITICAL(&verrou);
    return;
  }
  const uint8_t numero = donnees[3];
  if (!etat.premiere) etat.perdues += (uint8_t)(numero - etat.numero - 1);
  etat.premiere = false;
  etat.numero = numero;
  memcpy(etat.adresse, info->src_addr, 6);
  etat.rssi = info->rx_ctrl ? info->rx_ctrl->rssi : 0;
  for (int i = 0; i < 6; i++) {  // 5 axes puis l'interrupteur (0-4095, tient dans un int16)
    const int16_t v = lire16(donnees + 4 + 2 * i);
    if (etat.recues == 0 || v < etat.mini[i]) etat.mini[i] = v;
    if (etat.recues == 0 || v > etat.maxi[i]) etat.maxi[i] = v;
  }
  etat.boutons |= donnees[16];
  etat.recues++;
  portEXIT_CRITICAL(&verrou);
}
}  // namespace

void setup() {
  Serial.begin(115200);
  delay(1500);
  Serial.println("=== Diagnostic telecommande (ESP-NOW) ===");
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  esp_wifi_set_channel(CANAL, WIFI_SECOND_CHAN_NONE);
  if (esp_now_init() != ESP_OK) {
    Serial.println("ESP-NOW : echec du demarrage");
    return;
  }
  esp_now_register_recv_cb(recevoir);
  Serial.printf("ESP-NOW : pret, canal %u, adresse de la table %s\n", CANAL, WiFi.macAddress().c_str());
}

void loop() {
  delay(1000);
  Etat e;
  portENTER_CRITICAL(&verrou);
  e = etat;
  etat.recues = etat.perdues = etat.refusees = 0;
  etat.boutons = 0;
  portEXIT_CRITICAL(&verrou);
  if (e.recues == 0) {
    Serial.printf("rien recu (%lu trame(s) refusee(s))\n", (unsigned long)e.refusees);
    return;
  }
  Serial.printf("%2lu trames/s, %lu perdue(s), %d dBm, %02X:%02X:%02X:%02X:%02X:%02X", (unsigned long)e.recues,
                (unsigned long)e.perdues, e.rssi, e.adresse[0], e.adresse[1], e.adresse[2], e.adresse[3],
                e.adresse[4], e.adresse[5]);
  static const char* const NOMS[6] = {"joyG x", "joyG y", "levier", "joyD x", "joyD y", "inter"};
  for (int i = 0; i < 6; i++) Serial.printf(" | %s %5d..%5d", NOMS[i], e.mini[i], e.maxi[i]);
  Serial.printf(" | bouton %u\n", e.boutons & 1);
}
