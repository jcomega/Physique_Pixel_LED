#include "reseau.h"

#include <AsyncTCP.h>
#include <ESPAsyncWebServer.h>
#include <LittleFS.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_timer.h>

namespace noyau {

namespace {
AsyncWebServer serveur(80);
AsyncWebSocket ws("/ws");
Reseau* instance = nullptr;  // pour les rappels ESP-NOW et la minuterie

const char* const PAGE_ABSENTE =
    "<!DOCTYPE html><html lang=\"fr\"><meta charset=\"utf-8\"><body style=\"font-family:sans-serif\">"
    "<h1>PixelLED</h1><p>Page de la manette absente : envoyer le dossier data/ avec "
    "<code>pio run -e pixel -t uploadfs</code>.</p></body></html>";

// Un jeton valable : 1 à 24 lettres ou chiffres (généré par la page)
bool jetonValide(const char* j) {
  const size_t n = strlen(j);
  if (n == 0 || n > 24) return false;
  for (size_t i = 0; i < n; i++)
    if (!isalnum((unsigned char)j[i])) return false;
  return true;
}
}  // namespace

bool Reseau::demarrer(const char* nomWifi, const char* motDePasse, Entrees& entrees) {
  entrees_ = &entrees;
  // Page web : LittleFS (partition « spiffs » de partitions_32MB.csv), sans formatage auto
  pageOk_ = LittleFS.begin(false) && LittleFS.exists("/index.html");

  WiFi.mode(WIFI_AP);
  if (!WiFi.softAP(nomWifi, motDePasse, CANAL)) return false;

  // Télécommande : ESP-NOW sur le canal du point d'accès (pas fatal s'il ne démarre pas)
  instance = this;
  if (esp_now_init() == ESP_OK && esp_now_register_recv_cb(surTrame) == ESP_OK) {
    const esp_timer_create_args_t args = {.callback = surMinuterie, .arg = this, .name = "telecommande"};
    esp_timer_handle_t minuterie = nullptr;
    if (esp_timer_create(&args, &minuterie) == ESP_OK) esp_timer_start_periodic(minuterie, 100000);  // 100 ms
    Serial.printf("Reseau : telecommande ESP-NOW en ecoute, canal %u\n", CANAL);
  } else {
    Serial.println("Reseau : ESP-NOW n'a pas demarre (pas de telecommande)");
  }

  ws.onEvent([this](AsyncWebSocket*, AsyncWebSocketClient* client, AwsEventType type, void* arg, uint8_t* data,
                    size_t len) {
    if (type == WS_EVT_DISCONNECT) {
      surDeconnexion(client->id());
    } else if (type == WS_EVT_DATA) {
      const AwsFrameInfo* info = static_cast<AwsFrameInfo*>(arg);
      // Messages courts en un seul morceau uniquement
      if (!info->final || info->index != 0 || info->len != len || info->opcode != WS_TEXT || len > 40) return;
      char message[41];
      memcpy(message, data, len);
      message[len] = '\0';
      surMessage(client->id(), message);
    }
    // WS_EVT_CONNECT : rien, le téléphone s'identifie d'abord (« ID:<jeton> »)
  });
  serveur.addHandler(&ws);
  if (pageOk_) {
    serveur.serveStatic("/", LittleFS, "/").setDefaultFile("index.html");
  } else {
    serveur.on("/", HTTP_GET,
               [](AsyncWebServerRequest* r) { r->send(200, "text/html; charset=utf-8", PAGE_ABSENTE); });
  }
  serveur.begin();
  return true;
}

IPAddress Reseau::adresse() const { return WiFi.softAPIP(); }

void Reseau::surMessage(uint32_t client, const char* message) {
  if (strncmp(message, "ID:", 3) == 0) {
    identifier(client, message + 3);
    return;
  }
  const uint8_t joueur = joueurDuClient(client);
  if (joueur == 0) return;  // pas encore identifié : ignoré
  if (strcmp(message, "P") == 0) return;  // signal de présence : l'heure est notée, rien d'autre

  struct Correspondance {
    const char* commande;
    TypeEvenement type;
    uint8_t maintenu;  // bit de Entrees::maintenus() (0 : bouton sans état maintenu)
  };
  static const Correspondance commandes[] = {
      {"H", TypeEvenement::Haut, Entrees::MAINTENU_HAUT},     {"B", TypeEvenement::Bas, Entrees::MAINTENU_BAS},
      {"G", TypeEvenement::Gauche, Entrees::MAINTENU_GAUCHE}, {"D", TypeEvenement::Droite, Entrees::MAINTENU_DROITE},
      {"V", TypeEvenement::Valider, 0},                       {"DE", TypeEvenement::De, 0},
      {"MENU", TypeEvenement::Menu, 0},
  };
  for (const auto& c : commandes) {
    if (strcmp(message, c.commande) == 0) {
      if (c.maintenu) entrees_->maintenir(joueur, c.maintenu, true);
      entrees_->envoyer({c.type, joueur});
      return;
    }
    // Flèche relâchée : « H- », « B- »… (pas d'événement, seulement l'état maintenu)
    const size_t n = strlen(c.commande);
    if (c.maintenu && strncmp(message, c.commande, n) == 0 && strcmp(message + n, "-") == 0) {
      entrees_->maintenir(joueur, c.maintenu, false);
      Serial.printf("Relache : %s (joueur %u)\n", c.commande, joueur);
      return;
    }
  }
  if (strcmp(message, "CAL") == 0) {
    entrees_->recalibrer();
    envoyer(client, "msg", "Recalibrage : carte à plat, ne pas la toucher");
  }
}

// Place du joueur : la sienne s'il revient (même jeton), sinon une place jamais prise, sinon
// une place libérée par un joueur parti. Plus de place : « plein: ».
void Reseau::identifier(uint32_t client, const char* jeton) {
  if (!jetonValide(jeton)) return;
  uint8_t joueur = 0;
  uint32_t ancienClient = 0;
  portENTER_CRITICAL(&verrou_);
  for (uint8_t i = 0; i < MAX_JOUEURS && !joueur; i++)
    if (strcmp(joueurs_[i].jeton, jeton) == 0) joueur = i + 1;
  for (uint8_t i = 0; i < MAX_JOUEURS && !joueur; i++)
    if (joueurs_[i].jeton[0] == '\0') joueur = i + 1;
  for (uint8_t i = 0; i < MAX_JOUEURS && !joueur; i++)
    if (joueurs_[i].client == 0) joueur = i + 1;
  if (joueur) {
    Joueur& j = joueurs_[joueur - 1];
    ancienClient = j.client;  // même téléphone encore vu connecté (ancienne page) : remplacée
    strlcpy(j.jeton, jeton, sizeof(j.jeton));
    j.client = client;
    j.dernierMessage = millis();
  }
  portEXIT_CRITICAL(&verrou_);

  if (!joueur) {
    envoyer(client, "plein", "");
    return;
  }
  if (ancienClient && ancienClient != client) ws.close(ancienClient);
  char numero[4];
  snprintf(numero, sizeof(numero), "%u", joueur);
  envoyer(client, "id", numero);
  entrees_->relacherTout(joueur);  // nouvelle page : rien d'enfoncé
  if (ancienClient != client) entrees_->envoyer({TypeEvenement::Connexion, joueur});
}

void Reseau::surDeconnexion(uint32_t client) {
  uint8_t joueur = 0;
  portENTER_CRITICAL(&verrou_);
  for (uint8_t i = 0; i < MAX_JOUEURS; i++) {
    if (joueurs_[i].client == client) {
      joueurs_[i].client = 0;  // le jeton reste : le joueur retrouvera sa place
      joueur = i + 1;
    }
  }
  portEXIT_CRITICAL(&verrou_);
  if (joueur) {
    entrees_->relacherTout(joueur);
    entrees_->envoyer({TypeEvenement::Deconnexion, joueur});
  }
}

uint8_t Reseau::joueurDuClient(uint32_t client) {
  uint8_t joueur = 0;
  const uint32_t maintenant = millis();
  portENTER_CRITICAL(&verrou_);
  for (uint8_t i = 0; i < MAX_JOUEURS; i++) {
    if (joueurs_[i].client == client) {
      joueur = i + 1;
      joueurs_[i].dernierMessage = maintenant;
    }
  }
  portEXIT_CRITICAL(&verrou_);
  return joueur;
}

bool Reseau::connecte(uint8_t joueur) const {
  if (joueur < 1 || joueur > MAX_JOUEURS) return false;
  portENTER_CRITICAL(&verrou_);
  const bool c = joueurs_[joueur - 1].client != 0;
  portEXIT_CRITICAL(&verrou_);
  return c;
}

uint8_t Reseau::nombreConnectes() const {
  uint8_t n = 0;
  for (uint8_t j = 1; j <= MAX_JOUEURS; j++)
    if (connecte(j)) n++;
  return n;
}

void Reseau::envoyer(uint32_t client, const char* type, const char* valeur) {
  char texte[128];
  snprintf(texte, sizeof(texte), "%s:%s", type, valeur);
  if (client) {
    ws.text(client, texte);
  } else {
    ws.textAll(texte);
  }
}

void Reseau::texte(uint8_t joueur, const char* message) {
  if (joueur < 1 || joueur > MAX_JOUEURS) return;
  portENTER_CRITICAL(&verrou_);
  const uint32_t client = joueurs_[joueur - 1].client;
  portEXIT_CRITICAL(&verrou_);
  if (client) envoyer(client, "msg", message);
}

void Reseau::texteTous(const char* message) { envoyer(0, "msg", message); }

void Reseau::deTous(uint8_t valeur) {
  char v[4];
  snprintf(v, sizeof(v), "%u", valeur);
  envoyer(0, "de", v);
}

void Reseau::surTrame(const esp_now_recv_info_t*, const uint8_t* donnees, int taille) {
  telecommande::Trame trame;
  if (!instance || taille < 0 || !telecommande::lire(donnees, (size_t)taille, trame)) return;
  portENTER_CRITICAL(&instance->verrou_);
  const bool nouvelle = !instance->interprete_.active();
  const telecommande::Sortie sortie = instance->interprete_.recevoir(trame, millis());
  portEXIT_CRITICAL(&instance->verrou_);
  if (nouvelle) Serial.println("Telecommande : trames recues");
  instance->appliquer(sortie);
}

void Reseau::surMinuterie(void* moi) {
  Reseau* r = static_cast<Reseau*>(moi);
  portENTER_CRITICAL(&r->verrou_);
  const bool avant = r->interprete_.active();
  const telecommande::Sortie sortie = r->interprete_.silence(millis());
  const bool apres = r->interprete_.active();
  portEXIT_CRITICAL(&r->verrou_);
  if (avant && !apres) Serial.println("Telecommande : silence, tout relache");
  r->appliquer(sortie);
}

void Reseau::appliquer(const telecommande::Sortie& s) {
  constexpr uint8_t j = JOUEUR_TELECOMMANDE;
  static const struct {
    uint8_t bit;
    TypeEvenement type;
  } fleches[] = {{telecommande::FLECHE_HAUT, TypeEvenement::Haut},
                 {telecommande::FLECHE_BAS, TypeEvenement::Bas},
                 {telecommande::FLECHE_GAUCHE, TypeEvenement::Gauche},
                 {telecommande::FLECHE_DROITE, TypeEvenement::Droite}};
  // Bits des flèches = Entrees::MAINTENU_* (sans effet pour le joueur 0 : prévu pour l'étape 4)
  if (s.relachees) entrees_->maintenir(j, s.relachees, false);
  if (s.appuyees) entrees_->maintenir(j, s.appuyees, true);
  for (const auto& f : fleches)
    if (s.appuyees & f.bit) entrees_->envoyer({f.type, j});
  if (s.valider) entrees_->envoyer({TypeEvenement::Valider, j});
  if (s.de) entrees_->envoyer({TypeEvenement::De, j});
  if (s.menu) entrees_->envoyer({TypeEvenement::Menu, j});
}

bool Reseau::telecommandeActive() const {
  portENTER_CRITICAL(&verrou_);
  const bool a = interprete_.active();
  portEXIT_CRITICAL(&verrou_);
  return a;
}

void Reseau::entretien() {
  portENTER_CRITICAL(&verrou_);
  const uint32_t recues = interprete_.recues(), perdues = interprete_.perdues();
  portEXIT_CRITICAL(&verrou_);
  if (recues != recuesAffichees_)
    Serial.printf("Telecommande : %lu trame(s) recue(s), %lu perdue(s)\n",
                  (unsigned long)(recues - recuesAffichees_), (unsigned long)(perdues - perduesAffichees_));
  recuesAffichees_ = recues;
  perduesAffichees_ = perdues;

  // Joueurs muets (téléphone verrouillé) : place libérée tout de suite (le jeton reste), puis
  // connexion fermée ; sa fin, plus tard, ne correspondra plus à aucun joueur
  uint32_t aFermer[MAX_JOUEURS] = {};
  const uint32_t maintenant = millis();
  portENTER_CRITICAL(&verrou_);
  for (uint8_t i = 0; i < MAX_JOUEURS; i++) {
    Joueur& j = joueurs_[i];
    if (j.client && maintenant - j.dernierMessage > DELAI_ABSENCE_MS) {
      aFermer[i] = j.client;
      j.client = 0;
    }
  }
  portEXIT_CRITICAL(&verrou_);
  for (uint8_t i = 0; i < MAX_JOUEURS; i++) {
    if (!aFermer[i]) continue;
    entrees_->relacherTout(i + 1);
    entrees_->envoyer({TypeEvenement::Deconnexion, (uint8_t)(i + 1)});
    ws.close(aFermer[i]);
  }
  ws.cleanupClients();
}

}  // namespace noyau
