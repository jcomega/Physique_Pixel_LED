#pragma once
// Réseau : manettes web sur les téléphones des joueurs (décision du 2026-12-06, PLAN § 3).
// La carte crée son propre Wi-Fi (point d'accès) ; le joueur s'y connecte puis ouvre
// http://192.168.4.1. La page (data/index.html, envoyée avec « pio run -e pixel -t uploadfs »)
// est servie depuis LittleFS et dialogue avec la carte par WebSocket (/ws).
//
// Joueurs : 4 au plus, numérotés 1 à 4. Chaque navigateur garde un identifiant (localStorage) :
// un téléphone qui se reconnecte (mise en veille, page rechargée) retrouve son numéro.
// Commandes du téléphone -> événements de Entrees (Haut, Bas, Gauche, Droite, Valider, De,
// Connexion, Deconnexion, Menu) avec le numéro du joueur ; « Recalibrer » -> Entrees::recalibrer().
// Les flèches partent à l'appui (H, B, G, D) et envoient au relâchement H-, B-, G-, D- : état
// tenu dans Entrees::maintenus(), tout relâché à la déconnexion ou après DELAI_ABSENCE_MS.
// Le jeu lit donc les téléphones comme le reste, avec Entrees::prochain().
//
// Messages carte -> téléphone (texte du protocole, « type:valeur ») :
//   id:<n>     numéro du joueur        plein:     plus de place (4 joueurs déjà connectés)
//   msg:<txt>  texte d'indication      de:<v>     résultat du dé (animé sur la page)
//
// Présence : la page envoie « P » toutes les 2 s. Un téléphone verrouillé gèle la page sans
// fermer la connexion : sans nouvelles depuis 6 s, la carte la ferme (événement Deconnexion) ;
// au retour, la page se reconnecte et le joueur retrouve sa place (événement Connexion).
//
// Télécommande CyberBrick (telecommande/NOTES.md) : trames ESP-NOW reçues sur le même canal
// fixe que le point d'accès (CANAL), interprétées par lib/telecommande (flèches du joystick
// gauche avec état maintenu, bouton = Valider, appui long = Menu, levier vers le haut = Dé).
// Chaque télécommande (MAX_TELECOMMANDES au plus) prend une place de joueur comme un téléphone
// (mêmes règles ; son adresse radio sert de jeton : elle retrouve sa place) : événements Connexion
// et Deconnexion, flèches maintenues. Plus de trame depuis 0,5 s : tout est relâché ; depuis
// DELAI_ABSENCE_TELECOMMANDE_MS : Deconnexion (vérifié 10 fois par seconde). Axes analogiques
// transmis à Entrees::fixerAnalogique() à chaque trame. Table pleine : ses
// commandes sont ignorées. La table diffuse environ 5 fois par seconde les couleurs des joueurs de toutes
// les télécommandes (trame « PC », voir surCouleurs) : chacune y lit la sienne et l'affiche sur sa LED.
//
// Wi-Fi de la maison (accès à Internet) : voir connexion_maison.h, page http://192.168.4.1/wifi.
//
// Une seule instance. Démarrer après l'écran (mémoire interne) et après Entrees.
#include <Arduino.h>

#include "connexion_maison.h"
#include "envoi_fichiers.h"
#include "entrees.h"
#include "telecommande.h"

#include <esp_now.h>

namespace noyau {

class Reseau {
 public:
  static constexpr uint8_t MAX_JOUEURS = 4;
  static constexpr uint8_t CANAL = 1;  // canal Wi-Fi fixe : celui de telecommande/pixelled.py
  static constexpr uint8_t MAX_TELECOMMANDES = 2;

  // Démarre LittleFS, le point d'accès Wi-Fi, le serveur web et le WebSocket.
  // Retourne false si le Wi-Fi n'a pas démarré (pageOk() dit si la page a été trouvée).
  // motDePasseFichiers : celui de l'envoi de fichiers depuis le Mac (envoi_fichiers.h), vide = désactivé
  bool demarrer(const char* nomWifi, const char* motDePasse, Entrees& entrees, const char* motDePasseFichiers = "");
  EnvoiFichiers& fichiers() { return fichiers_; }
  bool pageOk() const { return pageOk_; }
  // Liaison au Wi-Fi de la maison (icône du menu) ; depuis la boucle principale
  wifimaison::Etat etatMaison() const { return maison_.etat(); }
  IPAddress adresse() const;

  // État des joueurs (1 à MAX_JOUEURS)
  bool connecte(uint8_t joueur) const;
  uint8_t nombreConnectes() const;

  // Messages vers les téléphones (depuis le jeu ; sans attente)
  void texte(uint8_t joueur, const char* message);
  void texteTous(const char* message);
  void deTous(uint8_t valeur);  // les pages animent le dé puis affichent la valeur

  // Pour la boucle principale, de temps en temps (≈ 1 fois par seconde) : ferme les
  // connexions muettes depuis DELAI_ABSENCE_MS et libère les connexions fermées ; affiche
  // sur le port série les trames de la télécommande reçues et perdues depuis la fois précédente
  void entretien();
  static constexpr uint32_t DELAI_ABSENCE_MS = 6000;
  static constexpr uint32_t DELAI_ABSENCE_TELECOMMANDE_MS = 3000;

 private:
  struct Joueur {
    char jeton[25] = "";   // identifiant gardé par le navigateur ("" = place jamais prise)
    uint32_t client = 0;   // numéro de connexion WebSocket en cours (0 = déconnecté)
    uint32_t dernierMessage = 0;  // millis() du dernier message reçu
    uint8_t telecommande = 0;     // 1..MAX_TELECOMMANDES : place tenue par cette télécommande
  };

  struct Telecommande {
    bool utilisee = false;   // adresse connue
    uint8_t adresse[6] = {};
    uint8_t joueur = 0;      // 0 = pas de place
    uint32_t derniere = 0;   // millis() de la dernière trame
    telecommande::Interprete interprete;
  };

  // Appelées par la tâche réseau (AsyncTCP)
  void surMessage(uint32_t client, const char* message);
  void surDeconnexion(uint32_t client);
  void identifier(uint32_t client, const char* jeton);
  // Place pour ce jeton (téléphone : client ; télécommande : numéro 1..MAX_TELECOMMANDES), sous
  // verrou_ : la sienne s'il revient, sinon une jamais prise, sinon une libérée. 0 = plein.
  // ancienClient : connexion WebSocket qui tenait encore cette place (à fermer).
  uint8_t prendrePlace(const char* jeton, uint32_t client, uint8_t telecommande, uint32_t& ancienClient);
  uint8_t joueurDuClient(uint32_t client);  // et note l'heure du message
  void envoyer(uint32_t client, const char* type, const char* valeur);

  // Télécommande : trame reçue (tâche Wi-Fi), silence vérifié par une minuterie (tâche esp_timer)
  static void surTrame(const esp_now_recv_info_t* info, const uint8_t* donnees, int taille);
  static void surMinuterie(void* moi);
  static void surCouleurs(void* moi);  // couleurs diffusées aux télécommandes
  void appliquer(const telecommande::Sortie& sortie, uint8_t joueur);  // -> événements, flèches

  ConnexionMaison maison_;  // Wi-Fi de la maison (page /wifi)
  EnvoiFichiers fichiers_;  // fichiers de la SD et de la page envoyés depuis le Mac
  Entrees* entrees_ = nullptr;
  bool pageOk_ = false;
  Joueur joueurs_[MAX_JOUEURS];
  Telecommande telecommandes_[MAX_TELECOMMANDES];  // protégées par verrou_
  uint32_t recuesAffichees_ = 0, perduesAffichees_ = 0;  // pour entretien() (toutes les télécommandes)
  mutable portMUX_TYPE verrou_ = portMUX_INITIALIZER_UNLOCKED;
};

}  // namespace noyau
