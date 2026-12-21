#include "journal.h"

#include <AsyncTCP.h>
#include <esp_log.h>
#include <esp_random.h>

namespace noyau {

Journal journal;

namespace {
vprintf_like_t vprintfOrigine = nullptr;  // sortie d'ESP-IDF avant redirection

// Messages d'ESP-IDF (ESP_LOG) : vers le journal, sauf en interruption (sortie d'origine)
int vprintfJournal(const char* format, va_list args) {
  if (xPortInIsrContext()) return vprintfOrigine ? vprintfOrigine(format, args) : 0;
  char texte[256];
  const int n = vsnprintf(texte, sizeof(texte), format, args);
  if (n <= 0) return n;
  journal.write((const uint8_t*)texte, strnlen(texte, sizeof(texte) - 1));
  return n;
}

struct Lecteur {
  AsyncClient* client = nullptr;
  uint64_t pos = 0;  // position du prochain octet à envoyer
};
Lecteur lecteurs[Journal::MAX_LECTEURS];  // seulement dans la tâche réseau (AsyncTCP)
AsyncServer* serveur = nullptr;

// Envoie à ce lecteur ce qui reste, autant que la connexion en accepte (tâche réseau)
void pousser(Lecteur& l) {
  static uint8_t tampon[1024];
  while (l.client && l.client->connected() && l.client->canSend()) {
    const size_t place = l.client->space();
    if (place == 0) break;
    size_t lus = 0;
    if (!journal.lire(l.pos, tampon, place < sizeof(tampon) ? place : sizeof(tampon), lus)) {
      static const char PERDU[] = "#perdu (lecteur trop lent)\n";
      l.client->add(PERDU, sizeof(PERDU) - 1);
      continue;
    }
    if (lus == 0) break;
    l.client->add((const char*)tampon, lus);
    if (!l.client->send()) break;
  }
}
}  // namespace

void Journal::demarrer() {
  if (anneau_) return;
  verrou_ = xSemaphoreCreateMutex();
  anneau_ = (uint8_t*)heap_caps_malloc(TAILLE, MALLOC_CAP_SPIRAM);
  demarrage_ = esp_random();
  vprintfOrigine = esp_log_set_vprintf(vprintfJournal);
}

size_t Journal::write(const uint8_t* donnees, size_t taille) {
  Serial.write(donnees, taille);
  if (!anneau_ || !verrou_ || xPortInIsrContext()) return taille;
  if (xSemaphoreTake(verrou_, pdMS_TO_TICKS(5)) != pdTRUE) return taille;  // occupé : port série seul
  ajouter(donnees, taille);
  xSemaphoreGive(verrou_);
  return taille;
}

void Journal::ajouter(const uint8_t* donnees, size_t taille) {
  for (size_t i = 0; i < taille; i++) {
    const uint8_t c = donnees[i];
    if (c == '\r') continue;
    if (debutLigne_) {  // « #n » devant chaque ligne (lecteurs réseau seulement)
      char numero[16];
      const int n = snprintf(numero, sizeof(numero), "#%lu ", (unsigned long)++ligne_);
      for (int k = 0; k < n; k++) anneau_[(total_++) % TAILLE] = (uint8_t)numero[k];
      debutLigne_ = false;
    }
    anneau_[(total_++) % TAILLE] = c;
    if (c == '\n') debutLigne_ = true;
  }
}

bool Journal::lire(uint64_t& pos, uint8_t* dest, size_t taille, size_t& lus) {
  lus = 0;
  if (!anneau_ || xSemaphoreTake(verrou_, pdMS_TO_TICKS(5)) != pdTRUE) return true;
  const uint64_t plusAncien = total_ > TAILLE ? total_ - TAILLE : 0;
  const bool ok = pos >= plusAncien;
  if (!ok) {
    // Trop ancien : reprise à la première ligne entière encore gardée
    pos = plusAncien;
    while (pos < total_ && anneau_[pos % TAILLE] != '\n') pos++;
    if (pos < total_) pos++;
  } else {
    while (lus < taille && pos < total_) dest[lus++] = anneau_[(pos++) % TAILLE];
  }
  xSemaphoreGive(verrou_);
  return ok;
}

uint64_t Journal::debutHistorique() {
  uint64_t pos = 0;
  if (!anneau_ || xSemaphoreTake(verrou_, portMAX_DELAY) != pdTRUE) return 0;
  if (total_ > TAILLE) {
    pos = total_ - TAILLE;
    while (pos < total_ && anneau_[pos % TAILLE] != '\n') pos++;
    if (pos < total_) pos++;
  }
  xSemaphoreGive(verrou_);
  return pos;
}

void Journal::ecouter(uint16_t port) {
  if (serveur || !anneau_) return;
  serveur = new AsyncServer(port);
  serveur->onClient(
      [](void*, AsyncClient* client) {
        Lecteur* l = nullptr;
        for (Lecteur& x : lecteurs)
          if (!x.client && !l) l = &x;
        if (!l) {  // déjà MAX_LECTEURS lecteurs
          client->onDisconnect([](void*, AsyncClient* c) { delete c; });
          client->close();
          return;
        }
        l->client = client;
        l->pos = journal.debutHistorique();
        char entete[32];
        const int n = snprintf(entete, sizeof(entete), "#journal %lu\n", (unsigned long)journal.demarrage());
        client->add(entete, n);
        client->setNoDelay(true);
        client->onDisconnect([l](void*, AsyncClient* c) {
          l->client = nullptr;
          delete c;
        });
        client->onPoll([l](void*, AsyncClient*) { pousser(*l); });               // ~toutes les 0,5 s
        client->onAck([l](void*, AsyncClient*, size_t, uint32_t) { pousser(*l); });  // place libérée
        client->onData([](void*, AsyncClient*, void*, size_t) {});                // ignoré
        pousser(*l);
      },
      nullptr);
  serveur->begin();
}

}  // namespace noyau
