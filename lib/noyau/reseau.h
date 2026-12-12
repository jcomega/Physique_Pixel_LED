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
// Une seule instance. Démarrer après l'écran (mémoire interne) et après Entrees.
#include <Arduino.h>

#include "entrees.h"

namespace noyau {

class Reseau {
 public:
  static constexpr uint8_t MAX_JOUEURS = 4;

  // Démarre LittleFS, le point d'accès Wi-Fi, le serveur web et le WebSocket.
  // Retourne false si le Wi-Fi n'a pas démarré (pageOk() dit si la page a été trouvée).
  bool demarrer(const char* nomWifi, const char* motDePasse, Entrees& entrees);
  bool pageOk() const { return pageOk_; }
  IPAddress adresse() const;

  // État des joueurs (1 à MAX_JOUEURS)
  bool connecte(uint8_t joueur) const;
  uint8_t nombreConnectes() const;

  // Messages vers les téléphones (depuis le jeu ; sans attente)
  void texte(uint8_t joueur, const char* message);
  void texteTous(const char* message);
  void deTous(uint8_t valeur);  // les pages animent le dé puis affichent la valeur

  // Pour la boucle principale, de temps en temps (≈ 1 fois par seconde) : ferme les
  // connexions muettes depuis DELAI_ABSENCE_MS et libère les connexions fermées
  void entretien();
  static constexpr uint32_t DELAI_ABSENCE_MS = 6000;

 private:
  struct Joueur {
    char jeton[25] = "";   // identifiant gardé par le navigateur ("" = place jamais prise)
    uint32_t client = 0;   // numéro de connexion WebSocket en cours (0 = déconnecté)
    uint32_t dernierMessage = 0;  // millis() du dernier message reçu
  };

  // Appelées par la tâche réseau (AsyncTCP)
  void surMessage(uint32_t client, const char* message);
  void surDeconnexion(uint32_t client);
  void identifier(uint32_t client, const char* jeton);
  uint8_t joueurDuClient(uint32_t client);  // et note l'heure du message
  void envoyer(uint32_t client, const char* type, const char* valeur);

  Entrees* entrees_ = nullptr;
  bool pageOk_ = false;
  Joueur joueurs_[MAX_JOUEURS];
  mutable portMUX_TYPE verrou_ = portMUX_INITIALIZER_UNLOCKED;
};

}  // namespace noyau
