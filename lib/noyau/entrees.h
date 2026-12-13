#pragma once
// Entrées du jeu : tout ce qui commande le jeu passe par ici.
// Une tâche FreeRTOS sur le cœur 0 lit, 50 fois par seconde :
//   - l'accéléromètre QMI8658 (inclinaison + détection de secousse) ;
//   - le bouton BOOT (avec anti-rebond).
// Inclinaison : relative à la position de la carte au démarrage (« à plat » = moyenne de 0,5 s
// de mesures stables, après 0,5 s de mise en route du capteur ; recommencée si la carte
// bouge) ; tient compte du capteur monté à l'envers. Ne pas bouger la carte au démarrage.
// Secousse : écart de plus de 0,3 g (réglable : seuilSecousse()) à la pesanteur, au plus une toutes les 500 ms.
// Les téléphones (webapp Wi-Fi, étape 5 du PLAN) ajouteront leurs commandes avec envoyer().
// Le jeu (cœur 1) lit la file d'événements avec prochain() et l'inclinaison avec
// inclinaison() ; il ne touche jamais lui-même à l'I2C ni au réseau.
//
// Bus I2C : partagé avec les codecs audio et les autres capteurs. Pour l'instant, seule la
// tâche des entrées l'utilise en continu (protection à ajouter à l'étape audio si besoin).
#include <Arduino.h>

#include "telecommande.h"

namespace noyau {

enum class TypeEvenement : uint8_t {
  Haut,
  Bas,
  Gauche,
  Droite,
  Valider,
  De,           // lancer de dé demandé
  Connexion,    // un téléphone se connecte
  Deconnexion,  // un téléphone se déconnecte
  Bouton,       // bouton BOOT de la carte
  Secousse,     // choc ou secousse détecté par l'accéléromètre
  Menu          // retour au menu demandé (bouton « Menu » d'un téléphone, confirmé)
};

struct Evenement {
  TypeEvenement type;
  uint8_t joueur;  // 0 = la table (bouton, accéléromètre) ; 1, 2… = téléphones
};

// Angles dans le repère de l'écran (une bille fait x += roulis, y += tangage) :
//   roulis > 0  : le bord DROIT de l'écran est plus bas
//   tangage > 0 : le bord BAS de l'écran est plus bas
struct Inclinaison {
  float roulis = 0;    // degrés
  float tangage = 0;   // degrés
  float total = 0;     // accélération totale en g (≈ 1 au repos)
  bool valide = false; // false tant que l'accéléromètre n'a rien donné
};

class Entrees {
 public:
  // Démarre l'I2C (broches de board_pins.h, passées par le programme), l'accéléromètre et la
  // tâche sur le cœur 0. Retourne false si la tâche n'a pas pu démarrer. Sans accéléromètre,
  // le bouton fonctionne quand même (voir accelerometreOk()).
  bool demarrer(int brocheSda, int brocheScl, int brocheBouton);
  bool accelerometreOk() const { return accelerometreOk_; }

  // Pour le jeu : prochain événement de la file, sans attendre. false si la file est vide.
  bool prochain(Evenement& evenement);

  // Pour les autres sources (webapp…), depuis n'importe quelle tâche. false si la file est
  // pleine (l'événement est perdu et compté dans perdus()).
  bool envoyer(const Evenement& evenement);

  Inclinaison inclinaison() const;  // dernière mesure (copie protégée)

  // Flèches des téléphones gardées enfoncées (conduite…) : masque des bits MAINTENU_* du joueur
  // (1 à MAX_JOUEURS ; 0 pour un autre numéro). Mis à jour par le module Reseau à l'appui et au
  // relâchement ; tout est relâché quand le téléphone se déconnecte ou se tait (verrouillé).
  // Chaque appui donne aussi l'événement habituel (Haut, Bas, Gauche, Droite).
  static constexpr uint8_t MAX_JOUEURS = 4;
  static constexpr uint8_t MAINTENU_HAUT = 1, MAINTENU_BAS = 2, MAINTENU_GAUCHE = 4, MAINTENU_DROITE = 8;
  uint8_t maintenus(uint8_t joueur) const;
  void maintenir(uint8_t joueur, uint8_t bits, bool appuye);  // depuis n'importe quelle tâche
  void relacherTout(uint8_t joueur);  // efface aussi ses axes analogiques

  // Axes analogiques de la télécommande du joueur (repère de l'écran, -1 à +1, voir
  // lib/telecommande) : false si ce joueur n'en a pas (téléphone, télécommande muette ou partie).
  // Mis à jour par le module Reseau à chaque trame.
  bool analogique(uint8_t joueur, telecommande::Analogique& axes) const;
  void fixerAnalogique(uint8_t joueur, const telecommande::Analogique& axes);  // depuis n'importe quelle tâche

  // Reprend la position « à plat » (carte posée et immobile) sans redémarrer : depuis
  // n'importe quelle tâche. L'inclinaison est invalide (valide = false) jusqu'à ce que
  // 0,5 s de mesures stables soient réunies.
  void recalibrer() { recalibrage_ = true; }
  // Seuil de détection d'une secousse (écart à 1 g), réglable à tout moment (écran Réglages)
  void seuilSecousse(float g) { seuilSecousse_ = g; }
  uint32_t perdus() const { return perdus_; }

  static const char* nom(TypeEvenement type);  // pour le port série

 private:
  static void tache(void* moi);
  void boucle();

  void* file_ = nullptr;  // QueueHandle_t (FreeRTOS)
  bool accelerometreOk_ = false;
  int brocheBouton_ = -1;
  volatile uint32_t perdus_ = 0;
  volatile bool recalibrage_ = false;
  volatile float seuilSecousse_ = 0.3f;  // écart à 1 g (0,6 g ne détectait pas assez)
  Inclinaison inclinaison_;
  uint8_t maintenus_[MAX_JOUEURS + 1] = {};  // indice = numéro du joueur (0 inutilisé)
  telecommande::Analogique analogiques_[MAX_JOUEURS + 1];
  bool analogiqueValide_[MAX_JOUEURS + 1] = {};
  mutable portMUX_TYPE verrou_ = portMUX_INITIALIZER_UNLOCKED;
};

}  // namespace noyau
