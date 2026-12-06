#pragma once
// Audio du jeu : haut-parleur (codec ES8311 + ampli) et 2 micros (ADC ES7210).
// Une tâche FreeRTOS sur le cœur 0 fait tout le travail (carte SD, conversion, I2S, I2C des
// codecs) ; le jeu (cœur 1) envoie seulement des ordres, qui ne bloquent jamais.
//
// Sons : WAV PCM 16 bits, mono ou stéréo, de 8 000 à 48 000 Hz (convertis à la volée en
// 48 kHz stéréo, le format des codecs). Un seul son à la fois : jouer() remplace le son en cours.
//   - jouer(chemin) : lu en continu depuis la carte SD (musique, longs sons) ;
//   - jouer(son)    : déjà en mémoire (chargerSon() au chargement du jeu, dans l'arène) ;
//     pour les sons courts et fréquents (pas d'accès SD, départ immédiat).
// Micros : ecouter(true) mesure le niveau des 2 micros quand aucun son ne joue. Haut-parleur
// et micros ne fonctionnent jamais en même temps : un son interrompt l'écoute, qui reprend
// toute seule à la fin du son.
// Ampli allumé seulement pendant les sons (pas de souffle au repos).
//
// Une seule instance (une seule carte). Wire doit déjà être démarré (Entrees::demarrer).
// Bus I2C partagé avec les entrées : la bibliothèque Wire protège chaque échange par un verrou.
#include <Arduino.h>

#include "stockage.h"

namespace noyau {

class Arene;

// Broches de board_pins.h, passées par le programme
struct BrochesAudio {
  int mclk, bclk, ws, dout, din, pa;
};

// Son chargé en mémoire (échantillons 16 bits entrelacés si stéréo)
struct Son {
  const int16_t* donnees = nullptr;
  uint32_t trames = 0;
  uint32_t frequence = 0;
  uint16_t canaux = 0;
};

class Audio {
 public:
  static constexpr uint8_t VOLUME_DEFAUT = 70;

  // Démarre l'I2S (48 kHz, 16 bits, stéréo), les deux codecs et la tâche sur le cœur 0.
  // Retourne false si l'I2S ou la tâche n'a pas pu démarrer.
  bool demarrer(const BrochesAudio& broches, uint8_t adresseHp, uint8_t adresseMicros, const Stockage& stockage,
                uint8_t volume = VOLUME_DEFAUT);
  bool hautParleurOk() const { return hautParleurOk_; }
  bool microsOk() const { return microsOk_; }

  // Ordres (n'attendent pas : false seulement si la file d'ordres est pleine)
  bool jouer(const char* chemin);  // fichier illisible ou format refusé : message sur le port série
  bool jouer(const Son& son);      // les données doivent rester valables pendant la lecture
  bool arreter();                  // arrête le son en cours et l'écoute
  bool volume(uint8_t volume);     // 0..100
  bool ecouter(bool actif);        // mesure des micros quand aucun son ne joue

  // État (mis à jour par la tâche : quelques ms après l'ordre)
  bool enLecture() const { return lecture_; }
  bool enEcoute() const { return ecoute_; }
  float progression() const;                         // 0..1 du son en cours
  void niveaux(float& gauche, float& droite) const;  // dBFS des micros (MIC1, MIC2)

  // Charge un WAV entier dans l'arène (au chargement du jeu, depuis le cœur qui alloue).
  // Retourne false si le fichier est absent, au mauvais format ou trop gros pour l'arène.
  static bool chargerSon(const Stockage& stockage, Arene& arene, const char* chemin, Son& son);

 private:
  static void tache(void* moi);
  void boucle();
  bool envoyer(const void* commande);

  void* file_ = nullptr;  // QueueHandle_t (FreeRTOS)
  const Stockage* stockage_ = nullptr;
  int brochePa_ = -1;
  bool hautParleurOk_ = false;
  bool microsOk_ = false;
  volatile bool lecture_ = false;
  volatile bool ecoute_ = false;
  volatile uint32_t tramesLues_ = 0;
  volatile uint32_t tramesTotal_ = 0;
  float niveauGauche_ = -96.0f, niveauDroite_ = -96.0f;
  mutable portMUX_TYPE verrou_ = portMUX_INITIALIZER_UNLOCKED;
};

}  // namespace noyau
