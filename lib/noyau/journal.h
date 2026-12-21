#pragma once
// Journal : tout ce que le programme écrit pour le port série, aussi lisible par le Wi-Fi.
// À utiliser à la place de Serial (journal.printf, journal.println…) : le texte part sur le port
// série comme avant et il est gardé dans un anneau de TAILLE octets en PSRAM, chaque ligne
// numérotée (« #n »), pour les lecteurs réseau.
//
// Lecture depuis le Mac : nc pixelled.local 23 (ou l'adresse de la carte sur le point d'accès).
// À la connexion, le lecteur reçoit « #journal <démarrage> » (nombre tiré au hasard à chaque
// démarrage de la carte), puis l'historique gardé, puis les nouvelles lignes (envoyées toutes
// les ~0,5 s au plus tard). Un lecteur trop lent perd le plus ancien (ligne « #perdu »).
// Les messages d'ESP-IDF (ESP_LOG : « E (…) sdmmc… ») passent aussi par le journal.
//
// Écrire est possible depuis n'importe quelle tâche (pas depuis une interruption ni sous
// portENTER_CRITICAL). Si l'anneau est occupé plus de 5 ms, le texte ne part que sur le port série.
#include <Arduino.h>

namespace noyau {

class Journal : public Print {
 public:
  static constexpr size_t TAILLE = 64 * 1024;
  static constexpr uint8_t MAX_LECTEURS = 2;

  // Après Serial.begin() : anneau en PSRAM, messages d'ESP-IDF redirigés. Avant : port série seul
  void demarrer();
  // Après le démarrage du Wi-Fi : serveur des lecteurs sur ce port TCP
  void ecouter(uint16_t port = 23);

  size_t write(uint8_t c) override { return write(&c, 1); }
  size_t write(const uint8_t* donnees, size_t taille) override;
  using Print::write;

  // Pour le serveur (tâche réseau) : copie au plus taille octets à partir de la position pos
  // du flux (pos avancé). false : pos trop ancien, ramené au plus ancien gardé (perte)
  bool lire(uint64_t& pos, uint8_t* dest, size_t taille, size_t& lus);
  uint64_t debutHistorique();  // position du début de la plus ancienne ligne entière gardée
  uint32_t demarrage() const { return demarrage_; }

 private:
  void ajouter(const uint8_t* donnees, size_t taille);  // sous verrou_

  uint8_t* anneau_ = nullptr;
  uint64_t total_ = 0;      // octets écrits dans l'anneau depuis le démarrage
  uint32_t ligne_ = 0;      // numéro de la dernière ligne commencée
  bool debutLigne_ = true;  // le prochain caractère commence une ligne
  uint32_t demarrage_ = 0;
  SemaphoreHandle_t verrou_ = nullptr;
};

extern Journal journal;

}  // namespace noyau
