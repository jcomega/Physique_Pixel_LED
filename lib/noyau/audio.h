#pragma once
// Audio du jeu : haut-parleur (codec ES8311 + ampli) et 2 micros (ADC ES7210).
// Une tâche FreeRTOS sur le cœur 0 fait tout le travail (carte SD, conversion, I2S, I2C des
// codecs) ; le jeu (cœur 1) envoie seulement des ordres, qui ne bloquent jamais.
//
// Sons : WAV PCM 16 bits, mono ou stéréo, de 8 000 à 48 000 Hz (convertis à la volée en
// 48 kHz stéréo, le format des codecs).
//   - jouer(chemin) : lu en continu depuis la carte SD (musique, longs sons), seul : il arrête
//     les sons en mémoire, et un son en mémoire l'arrête ;
//   - jouer(son)    : déjà en mémoire (chargerSon() au chargement du jeu, dans l'arène) ;
//     pour les sons courts et fréquents (pas d'accès SD, départ immédiat). Voix 0 : remplace
//     le son en mémoire précédent de cette voix ;
//   - jouer(son, voix, volume, boucle) : mélangeur de NB_VOIX voix en même temps (moteur en
//     boucle + pièce + choc…) ; regler(voix, volume, vitesse) à chaque image (vitesse de
//     lecture : plus aiguë quand le moteur tourne vite), sans passer par la file d'ordres.
// Micros : ecouter(true) mesure le niveau des 2 micros quand aucun son ne joue. Haut-parleur
// et micros ne fonctionnent jamais en même temps : un son interrompt l'écoute, qui reprend
// toute seule à la fin du son.
// enregistrer() garde la voix (16 kHz, mono, moyenne des 2 micros) dans la mémoire donnée par le jeu.
// Ampli allumé seulement pendant les sons (pas de souffle au repos).
// Pendant les sons, les réglages du codec du haut-parleur sont vérifiés chaque seconde et réécrits
// s'ils sont perdus (message « ES8311 » sur le port série).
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
  static constexpr uint8_t NB_VOIX = 4;

  // Démarre l'I2S (48 kHz, 16 bits, stéréo), les deux codecs et la tâche sur le cœur 0.
  // Retourne false si l'I2S ou la tâche n'a pas pu démarrer.
  bool demarrer(const BrochesAudio& broches, uint8_t adresseHp, uint8_t adresseMicros, const Stockage& stockage,
                uint8_t volume = VOLUME_DEFAUT);
  bool hautParleurOk() const { return hautParleurOk_; }
  bool microsOk() const { return microsOk_; }

  // Ordres (n'attendent pas : false seulement si la file d'ordres est pleine)
  bool jouer(const char* chemin);  // fichier illisible ou format refusé : message sur le port série
  bool jouer(const Son& son);      // voix 0 ; les données doivent rester valables pendant la lecture
  bool jouer(const Son& son, uint8_t voix, float volume, bool boucle = false);  // volume 0..1
  // Son qui arrive petit à petit (voix 0) : jouerFlux() avec ce qui est déjà là (son.trames), puis
  // allongerFlux() au fil des arrivées, fini = true avec la longueur totale
  bool jouerFlux(const Son& son);
  void allongerFlux(uint32_t trames, bool fini);
  void regler(uint8_t voix, float volume, float vitesse);  // n'attend pas, sans file (chaque image)
  bool arreterVoix(uint8_t voix);
  bool arreter();                  // arrête tous les sons et l'écoute
  bool volume(uint8_t volume);     // 0..100
  bool ecouter(bool actif);        // mesure des micros quand aucun son ne joue

  // Enregistre la voix (FREQUENCE_VOIX, mono) dans destination ; arrête les sons en cours. La mémoire
  // doit rester valable tant que enEnregistrement() (arreter() l'interrompt : attendre false)
  static constexpr uint32_t FREQUENCE_VOIX = 16000;
  bool enregistrer(int16_t* destination, uint32_t echantillons);
  bool enEnregistrement() const { return enregistrement_; }
  uint32_t enregistres() const { return enregistres_; }  // échantillons déjà écrits

  // État (mis à jour par la tâche : quelques ms après l'ordre)
  bool enLecture() const { return lecture_; }
  bool enEcoute() const { return ecoute_; }
  float progression() const;                         // 0..1 du fichier ou de la voix 0
  // Échantillon de la voix 0 (jouerFlux) en cours de mélange, 0 si elle ne joue pas ; mis à jour à chaque
  // bloc, un peu en avance sur ce qu'on entend (tampons de l'I2S)
  uint32_t positionFlux() const { return positionFlux_; }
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
  volatile bool enregistrement_ = false;
  volatile uint32_t fluxTrames_ = 0;
  volatile bool fluxFini_ = true;
  volatile uint32_t enregistres_ = 0;
  volatile uint32_t tramesLues_ = 0;
  volatile uint32_t positionFlux_ = 0;
  volatile uint32_t tramesTotal_ = 0;
  float niveauGauche_ = -96.0f, niveauDroite_ = -96.0f;
  float volumeVoix_[NB_VOIX] = {1, 1, 1, 1};  // réglages des voix (verrou_), lus à chaque bloc
  float vitesseVoix_[NB_VOIX] = {1, 1, 1, 1};
  mutable portMUX_TYPE verrou_ = portMUX_INITIALIZER_UNLOCKED;
};

}  // namespace noyau
