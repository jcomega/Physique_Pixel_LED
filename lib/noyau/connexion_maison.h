#pragma once
// Connexion au Wi-Fi de la maison (accès à Internet), en plus du point d'accès PixelLED.
// Page de configuration http://192.168.4.1/wifi (depuis un téléphone relié à PixelLED) :
// recherche des réseaux, nom et mot de passe gardés dans la NVS (espace « wifimaison »),
// état de la liaison. Une fois reliée, la carte répond aussi à http://pixelled.local.
//
// La box doit être sur le canal des télécommandes (Reseau::CANAL) : sur un autre canal, la carte
// la quitte tout de suite et ne réessaie plus (sinon point d'accès et télécommandes changeraient
// de canal). Logique des essais (délais, canal) dans lib/wifimaison, testée en native.
// La recherche des réseaux parcourt tous les canaux (~2 s) : télécommandes et téléphones peuvent
// décrocher un instant ; elle n'a lieu qu'à la demande de la page.
//
// Tout le travail Wi-Fi se fait dans entretien() (boucle principale) : les pages et les
// événements Wi-Fi (autres tâches) ne font que déposer des demandes.
#include <Arduino.h>

#include "wifi_maison.h"

class AsyncWebServer;

namespace noyau {

class ConnexionMaison {
 public:
  // Après WiFi.mode(WIFI_AP_STA) et avant les pages servies depuis LittleFS : lit le réseau
  // enregistré, ajoute les pages /wifi au serveur, démarre mDNS (pixelled.local)
  void demarrer(uint8_t canal, AsyncWebServer& serveur);
  // Boucle principale, environ toutes les 1 à 2 s
  void entretien();
  bool relie() const { return suivi_.etat() == wifimaison::Etat::RELIE; }
  wifimaison::Etat etat() const { return suivi_.etat(); }  // depuis la boucle principale

 private:
  void lancerTentative();
  void preparerEtat();                       // texte JSON de /wifi/etat
  void lireRecherche();                      // résultats de la recherche -> JSON
  void enregistrer(const char* ssid, const char* mdp);

  uint8_t canal_ = 1;
  wifimaison::Suivi suivi_;  // seulement dans entretien()
  char ssid_[33] = "";
  char mdp_[65] = "";
  bool rechercheEnCours_ = false;
  wifimaison::Etat etatAffiche_ = wifimaison::Etat::AUCUN;  // pour les messages du port série
};

}  // namespace noyau
