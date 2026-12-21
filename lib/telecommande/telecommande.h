#pragma once
// Télécommande CyberBrick (étape 3, voir telecommande/NOTES.md) : lecture des trames ESP-NOW de
// telecommande/pixelled.py et interprétation en commandes du jeu.
// C++ pur, sans allocation : testé sur le Mac (pio test -e native). La réception radio est dans
// lib/noyau/reseau.cpp.
//
// Trame (17 octets, petit-boutiste) : "PX" | version 1 | numéro (0-255)
//   | 5 axes int16 centrés sur le repos (joystick G X, G Y, levier, joystick D X, D Y ; environ ±2000)
//   | interrupteur uint16 brut (0-4095) | boutons (bit 0 = bouton appuyé)
// Sens mesurés : haut = Y négatif, bas = Y positif, GAUCHE = X POSITIF, droite = X négatif ;
// levier vers le haut = positif.
//
// Interprétation (Interprete) :
//   - joystick gauche -> flèches, avec hystérésis : enfoncée au-delà de SEUIL_APPUI, relâchée
//     en deçà de SEUIL_RELACHE (une diagonale enfonce deux flèches) ;
//   - bouton relâché avant DUREE_APPUI_LONG_MS -> Valider (au relâchement) ; tenu
//     DUREE_APPUI_LONG_MS -> Menu (tout de suite, puis plus rien jusqu'au relâchement) ;
//   - levier poussé vers le haut au-delà de SEUIL_LEVIER -> Dé, une fois par poussée
//     (réarmé en deçà de SEUIL_RELACHE) ;
//   - plus de trame depuis DELAI_SILENCE_MS -> tout relâché (silence()).
#include <cstddef>
#include <cstdint>

namespace telecommande {

constexpr size_t TAILLE_TRAME = 17;
constexpr uint8_t VERSION = 1;

enum Axe : uint8_t { JOY_G_X, JOY_G_Y, LEVIER, JOY_D_X, JOY_D_Y, NB_AXES };

struct Trame {
  uint8_t numero = 0;
  int16_t axes[NB_AXES] = {};
  uint16_t interrupteur = 0;
  uint8_t boutons = 0;
};

// false si ce n'est pas une trame PixelLED valable (taille, "PX", version)
bool lire(const uint8_t* donnees, size_t taille, Trame& trame);

// Axes en -1 à +1 dans le repère de l'écran : x > 0 = droite, y > 0 = bas ; levier > 0 = vers le
// haut. Zone morte ZONE_MORTE_AXE autour du repos (dérive mesurée jusqu'à ~60), pleine course à
// PLEINE_COURSE (les axes vont jusqu'à ~2000).
constexpr int16_t ZONE_MORTE_AXE = 150;
constexpr int16_t PLEINE_COURSE = 1900;
float normaliser(int16_t brut);  // brut centré -> -1..+1 (même sens)
struct Analogique {
  float gx = 0, gy = 0;  // joystick gauche
  float levier = 0;      // « joystick droit à une position »
  float dx = 0, dy = 0;  // joystick droit
};
Analogique analogique(const Trame& trame);  // X retourné (gauche = X positif dans la trame)

// Bits des flèches : mêmes valeurs que noyau::Entrees::MAINTENU_*
constexpr uint8_t FLECHE_HAUT = 1, FLECHE_BAS = 2, FLECHE_GAUCHE = 4, FLECHE_DROITE = 8;

constexpr int16_t SEUIL_APPUI = 1200;
constexpr int16_t SEUIL_RELACHE = 600;
constexpr int16_t SEUIL_LEVIER = 1500;
constexpr uint32_t DUREE_APPUI_LONG_MS = 2000;
constexpr uint32_t DELAI_SILENCE_MS = 500;

// Ce qui a changé depuis la trame précédente
struct Sortie {
  uint8_t appuyees = 0;    // flèches qui viennent d'être enfoncées (un événement chacune)
  uint8_t relachees = 0;   // flèches qui viennent d'être relâchées
  uint8_t maintenues = 0;  // flèches enfoncées après cette trame
  bool valider = false, de = false, menu = false;
};

class Interprete {
 public:
  // Trame reçue à l'instant maintenantMs (même numéro que la précédente : doublon ignoré)
  Sortie recevoir(const Trame& trame, uint32_t maintenantMs);
  // À appeler régulièrement : sans trame depuis DELAI_SILENCE_MS, relâche tout (une seule fois)
  Sortie silence(uint32_t maintenantMs);

  bool active() const { return active_; }    // des trames arrivent
  uint32_t recues() const { return recues_; }
  uint32_t perdues() const { return perdues_; }  // d'après les numéros des trames

 private:
  void oublier();  // état de repos (rien d'enfoncé)

  bool active_ = false;
  uint8_t numero_ = 0;
  uint32_t derniere_ = 0;  // instant de la dernière trame
  uint32_t recues_ = 0, perdues_ = 0;
  uint8_t fleches_ = 0;
  bool boutonEnfonce_ = false, menuEnvoye_ = false;
  uint32_t debutAppui_ = 0;
  bool levierArme_ = true;
};

// Levier analogique (-1..+1) des jeux : une action par poussée, quelle que soit sa position de repos. Certains
// leviers ne reviennent pas au milieu (relevé le 2026-12-21 : après une poussée vers le bas, il reste entre 30 et
// 60 % de sa course) : une poussée est finie quand le levier recule de RECUL depuis le point le plus loin atteint,
// et la suivante compte quand il repasse le SEUIL en s'éloignant d'au moins RECUL de là où il s'était arrêté.
class Poussees {
 public:
  static constexpr float SEUIL = 0.6f, RECUL = 0.25f;

  int lire(float v);  // à chaque image : +1 (vers le haut) ou -1 (vers le bas) au début d'une poussée, sinon 0
  void oublier();     // plus de télécommande : comme au repos

 private:
  int8_t sens_ = 0;        // poussée en cours : +1, -1 ; 0 = prêt
  int8_t precedent_ = 0;   // sens de la dernière poussée
  float extreme_ = 0;      // pendant une poussée : le plus loin atteint
  float creux_ = 0;        // une fois prêt : le plus près du milieu atteint, dans le sens de la dernière poussée
};

}  // namespace telecommande
