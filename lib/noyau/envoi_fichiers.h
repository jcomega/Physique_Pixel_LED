#pragma once
// Envoi de fichiers depuis le Mac par le Wi-Fi (tools/envoi_fichiers.py) : carte microSD (zone
// « sd », modèle : dossier sdcard/ du dépôt) et page des téléphones en LittleFS (zone « page »,
// dossier data/). Adresses web, toutes avec l'en-tête « X-Mot-De-Passe » (celui des mises à jour,
// secrets.ini) :
//   GET  /fichiers/liste?zone=sd[&verifier=1]   lance ou lit la liste (chemin, taille, MD5) ;
//        {"encours":true} tant qu'elle n'est pas prête (calcul dans une tâche du cœur 0)
//   POST /fichiers/envoi?zone=sd&chemin=/sons/a.wav&md5=<32 hex>   corps = contenu du fichier :
//        écrit dans <chemin>.tmp, vérifie le MD5, puis remplace le fichier
//   POST /fichiers/supprimer?zone=sd&chemin=/sons/a.wav
// Empreintes : cache /.empreintes sur chaque zone (taille, date, MD5) ; un fichier de même taille
// et même date n'est pas relu (verifier=1 : tout est relu). Un envoi à la fois ; tout est refusé
// pendant une partie (autoriser(false)) : écrire sur la SD est lent (~0,2 Mo/s).
#include <Arduino.h>

class AsyncWebServer;

namespace noyau {

class EnvoiFichiers {
 public:
  // Ajoute les adresses au serveur (avant les fichiers servis depuis LittleFS). motDePasse vide :
  // envoi désactivé
  void demarrer(AsyncWebServer& serveur, const char* motDePasse);
  // false pendant une partie, true au menu (boucle principale)
  void autoriser(bool oui);
};

}  // namespace noyau
