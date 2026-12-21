#include "reseau.h"
#include "journal.h"

#include <AsyncTCP.h>
#include <ESPAsyncWebServer.h>
#include <LittleFS.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_random.h>
#include <esp_timer.h>

namespace noyau {

namespace {
AsyncWebServer serveur(80);
AsyncWebSocket ws("/ws");
Reseau* instance = nullptr;  // pour les rappels ESP-NOW et la minuterie
esp_timer_handle_t minuterieCouleurs = nullptr;  // envoi des couleurs, relancée à chaque fois

// Prochain envoi des couleurs dans 150 à 250 ms, tiré au hasard : à intervalle fixe, les envois tombaient
// tous au même moment du cycle de la télécommande, parfois dans un moment où elle n'écoute pas,
// et elle ne recevait plus rien pendant plus d'une minute
void relancerCouleurs() { esp_timer_start_once(minuterieCouleurs, (150 + esp_random() % 101) * 1000); }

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

bool Reseau::demarrer(const char* nomWifi, const char* motDePasse, Entrees& entrees, const char* motDePasseFichiers) {
  entrees_ = &entrees;
  // Page web : LittleFS (partition « spiffs » de partitions_32MB.csv), sans formatage auto
  pageOk_ = LittleFS.begin(false) && LittleFS.exists("/index.html");

  // Point d'accès (téléphones) + station jamais connectée : la station diffuse les couleurs aux
  // télécommandes (une trame diffusée par le point d'accès porte son identifiant de réseau et les
  // télécommandes, connectées à aucun réseau, l'ignorent)
  WiFi.setHostname("pixelled");  // nom donné à la box
  WiFi.mode(WIFI_AP_STA);
  if (!WiFi.softAP(nomWifi, motDePasse, CANAL)) return false;
  WiFi.disconnect();  // station : ne cherche aucun réseau

  // Télécommande : ESP-NOW sur le canal du point d'accès (pas fatal s'il ne démarre pas)
  instance = this;
  // Diffusion (adresse FF:FF:FF:FF:FF:FF) déclarée une fois : couleurs envoyées à toutes les télécommandes
  esp_now_peer_info_t diffusion = {};
  memset(diffusion.peer_addr, 0xFF, 6);
  diffusion.channel = 0;  // canal actuel (CANAL)
  diffusion.ifidx = WIFI_IF_STA;  // voir plus haut
  diffusion.encrypt = false;
  if (esp_now_init() == ESP_OK && esp_now_register_recv_cb(surTrame) == ESP_OK &&
      esp_now_add_peer(&diffusion) == ESP_OK) {
    const esp_timer_create_args_t args = {.callback = surMinuterie, .arg = this, .name = "telecommande"};
    esp_timer_handle_t minuterie = nullptr;
    if (esp_timer_create(&args, &minuterie) == ESP_OK) esp_timer_start_periodic(minuterie, 100000);  // 100 ms
    const esp_timer_create_args_t argsCouleurs = {.callback = surCouleurs, .arg = this, .name = "couleurs"};
    if (esp_timer_create(&argsCouleurs, &minuterieCouleurs) == ESP_OK) relancerCouleurs();
    journal.printf("Reseau : telecommande ESP-NOW en ecoute, canal %u\n", CANAL);
  } else {
    journal.println("Reseau : ESP-NOW n'a pas demarre (pas de telecommande)");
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
  maison_.demarrer(CANAL, serveur);  // pages /wifi, avant les fichiers de LittleFS
  fichiers_.demarrer(serveur, motDePasseFichiers);  // adresses /fichiers/…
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
      journal.printf("Relache : %s (joueur %u)\n", c.commande, joueur);
      return;
    }
  }
  if (strcmp(message, "CAL") == 0) {
    entrees_->recalibrer();
    envoyer(client, "msg", "Recalibrage : carte à plat, ne pas la toucher");
  }
}

// Place du joueur : la sienne s'il revient (même jeton), sinon une place jamais prise, sinon
// une place libérée par un joueur parti (ni téléphone ni télécommande). Appelée sous verrou_.
uint8_t Reseau::prendrePlace(const char* jeton, uint32_t client, uint8_t telecommande, uint32_t& ancienClient) {
  uint8_t joueur = 0;
  for (uint8_t i = 0; i < MAX_JOUEURS && !joueur; i++)
    if (strcmp(joueurs_[i].jeton, jeton) == 0) joueur = i + 1;
  for (uint8_t i = 0; i < MAX_JOUEURS && !joueur; i++)
    if (joueurs_[i].jeton[0] == '\0') joueur = i + 1;
  for (uint8_t i = 0; i < MAX_JOUEURS && !joueur; i++)
    if (joueurs_[i].client == 0 && joueurs_[i].telecommande == 0) joueur = i + 1;
  ancienClient = 0;
  if (joueur) {
    Joueur& j = joueurs_[joueur - 1];
    ancienClient = j.client;  // même téléphone encore vu connecté (ancienne page) : remplacée
    strlcpy(j.jeton, jeton, sizeof(j.jeton));
    j.client = client;
    j.telecommande = telecommande;
    j.dernierMessage = millis();
  }
  return joueur;
}

// Téléphone qui s'identifie. Plus de place : « plein: ».
void Reseau::identifier(uint32_t client, const char* jeton) {
  if (!jetonValide(jeton)) return;
  uint32_t ancienClient = 0;
  portENTER_CRITICAL(&verrou_);
  const uint8_t joueur = prendrePlace(jeton, client, 0, ancienClient);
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
    if (client && joueurs_[i].client == client) {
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
  const bool c = joueurs_[joueur - 1].client != 0 || joueurs_[joueur - 1].telecommande != 0;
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

// Couleurs des joueurs 1 à 4 : les mêmes que data/index.html (et lib/noyau/menu.cpp)
namespace {
const uint8_t COULEURS[Reseau::MAX_JOUEURS][3] = {{255, 64, 64}, {64, 160, 255}, {64, 255, 64}, {255, 208, 0}};
}

void Reseau::surTrame(const esp_now_recv_info_t* info, const uint8_t* donnees, int taille) {
  telecommande::Trame trame;
  if (!instance || !info || taille < 0 || !telecommande::lire(donnees, (size_t)taille, trame)) return;
  Reseau& r = *instance;
  const uint32_t maintenant = millis();
  telecommande::Sortie sortie;
  uint8_t joueur = 0, nouveauJoueur = 0;
  bool nouvelle = false;
  portENTER_CRITICAL(&r.verrou_);
  // Télécommande déjà connue (même adresse), sinon une case libre ; plus de case : ignorée
  int n = -1;
  for (int i = 0; i < MAX_TELECOMMANDES && n < 0; i++)
    if (r.telecommandes_[i].utilisee && memcmp(r.telecommandes_[i].adresse, info->src_addr, 6) == 0) n = i;
  for (int i = 0; i < MAX_TELECOMMANDES && n < 0; i++) {
    if (!r.telecommandes_[i].utilisee) {
      n = i;
      r.telecommandes_[i].utilisee = true;
      memcpy(r.telecommandes_[i].adresse, info->src_addr, 6);
    }
  }
  if (n >= 0) {
    Telecommande& t = r.telecommandes_[n];
    nouvelle = !t.interprete.active();
    sortie = t.interprete.recevoir(trame, maintenant);
    t.derniere = maintenant;
    if (!t.joueur) {
      // Jeton = « T » + adresse en hexadécimal : la télécommande retrouve sa place
      char jeton[14];
      snprintf(jeton, sizeof(jeton), "T%02X%02X%02X%02X%02X%02X", t.adresse[0], t.adresse[1], t.adresse[2],
               t.adresse[3], t.adresse[4], t.adresse[5]);
      uint32_t ancienClient = 0;
      t.joueur = r.prendrePlace(jeton, 0, (uint8_t)(n + 1), ancienClient);
      nouveauJoueur = t.joueur;
    }
    joueur = t.joueur;
  }
  portEXIT_CRITICAL(&r.verrou_);
  if (n < 0) return;
  if (nouvelle) journal.printf("Telecommande %d : trames recues\n", n + 1);
  if (nouveauJoueur) {
    journal.printf("Telecommande %d : joueur %u\n", n + 1, nouveauJoueur);
    r.entrees_->relacherTout(nouveauJoueur);
    r.entrees_->envoyer({TypeEvenement::Connexion, nouveauJoueur});
  }
  if (joueur) {  // table pleine : commandes ignorées
    r.entrees_->fixerAnalogique(joueur, telecommande::analogique(trame));
    r.appliquer(sortie, joueur);
  }
}

// Toutes les 100 ms (tâche esp_timer) : silence (tout relâché), déconnexion
void Reseau::surMinuterie(void* moi) {
  Reseau& r = *static_cast<Reseau*>(moi);
  for (int n = 0; n < MAX_TELECOMMANDES; n++) {
    Telecommande& t = r.telecommandes_[n];
    portENTER_CRITICAL(&r.verrou_);
    // Heure lue sous le verrou : aucune trame (surTrame, autre tâche) ne peut être plus récente
    const uint32_t maintenant = millis();
    const bool utilisee = t.utilisee;
    const bool avant = t.interprete.active();
    const telecommande::Sortie sortie = t.interprete.silence(maintenant);
    const bool silence = avant && !t.interprete.active();
    uint8_t joueur = t.joueur, parti = 0;
    if (joueur && (int32_t)(maintenant - t.derniere) > (int32_t)DELAI_ABSENCE_TELECOMMANDE_MS) {
      r.joueurs_[joueur - 1].telecommande = 0;  // le jeton reste : elle retrouvera sa place
      t.joueur = 0;
      parti = joueur;
    }
    portEXIT_CRITICAL(&r.verrou_);
    if (!utilisee) continue;

    if (silence) journal.printf("Telecommande %d : silence, tout relache\n", n + 1);
    if (joueur) r.appliquer(sortie, joueur);
    if (silence && joueur && !parti) r.entrees_->relacherTout(joueur);  // axes analogiques oubliés
    if (parti) {
      journal.printf("Telecommande %d : deconnectee (joueur %u)\n", n + 1, parti);
      r.entrees_->relacherTout(parti);
      r.entrees_->envoyer({TypeEvenement::Deconnexion, parti});
    }
  }
}

// Toutes les 150 à 250 ms (tâche esp_timer, voir relancerCouleurs) : couleurs diffusées, une trame
// pour toutes les télécommandes qui ont une place (un envoi direct n'arrivait qu'à une télécommande
// à la fois, l'autre restait sans accusé pendant des minutes).
// « PC » | version 1 | nombre n | n x (adresse 6 octets, joueur, rouge, vert, bleu)
void Reseau::surCouleurs(void* moi) {
  Reseau& r = *static_cast<Reseau*>(moi);
  relancerCouleurs();
  uint8_t message[4 + MAX_TELECOMMANDES * 10] = {'P', 'C', 1, 0};
  size_t taille = 4;
  portENTER_CRITICAL(&r.verrou_);
  for (const Telecommande& t : r.telecommandes_) {
    if (!t.utilisee || !t.joueur) continue;
    memcpy(message + taille, t.adresse, 6);
    message[taille + 6] = t.joueur;
    memcpy(message + taille + 7, COULEURS[t.joueur - 1], 3);
    taille += 10;
    message[3]++;
  }
  portEXIT_CRITICAL(&r.verrou_);
  if (!message[3]) return;
  static const uint8_t DIFFUSION[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
  static uint32_t refus = 0;
  const esp_err_t e = esp_now_send(DIFFUSION, message, taille);
  if (e != ESP_OK && refus++ % 50 == 0)  // au plus un message toutes les 10 s
    journal.printf("Telecommande : diffusion des couleurs refusee (0x%x, %lu fois)\n", e, (unsigned long)refus);
}

void Reseau::appliquer(const telecommande::Sortie& s, uint8_t j) {
  static const struct {
    uint8_t bit;
    TypeEvenement type;
  } fleches[] = {{telecommande::FLECHE_HAUT, TypeEvenement::Haut},
                 {telecommande::FLECHE_BAS, TypeEvenement::Bas},
                 {telecommande::FLECHE_GAUCHE, TypeEvenement::Gauche},
                 {telecommande::FLECHE_DROITE, TypeEvenement::Droite}};
  // Bits des flèches = Entrees::MAINTENU_*
  if (s.relachees) entrees_->maintenir(j, s.relachees, false);
  if (s.appuyees) entrees_->maintenir(j, s.appuyees, true);
  for (const auto& f : fleches)
    if (s.appuyees & f.bit) entrees_->envoyer({f.type, j});
  if (s.valider) entrees_->envoyer({TypeEvenement::Valider, j});
  if (s.de) entrees_->envoyer({TypeEvenement::De, j});
  if (s.menu) entrees_->envoyer({TypeEvenement::Menu, j});
}

void Reseau::entretien() {
  maison_.entretien();

  uint32_t recues = 0, perdues = 0;
  portENTER_CRITICAL(&verrou_);
  for (const Telecommande& t : telecommandes_) {
    recues += t.interprete.recues();
    perdues += t.interprete.perdues();
  }
  portEXIT_CRITICAL(&verrou_);
  if (recues != recuesAffichees_)
    journal.printf("Telecommande : %lu trame(s) recue(s), %lu perdue(s)\n",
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
