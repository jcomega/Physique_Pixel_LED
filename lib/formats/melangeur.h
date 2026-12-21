#pragma once
// Mélangeur audio : NB_VOIX sons en mémoire joués en même temps, vers le format des codecs
// (48 kHz, stéréo, 16 bits). C++ pur, sans allocation : testé sur le Mac (pio test -e native).
// Chaque voix a un volume (0..1), une vitesse de lecture (1 = normale, 2 = une octave plus
// aigu et deux fois plus court : moteur) et peut tourner en boucle. Interpolation linéaire,
// mono joué sur les deux canaux, somme bornée (pas de saturation qui repart à l'envers).
#include <cstddef>
#include <cstdint>

namespace formats {

class Melangeur {
 public:
  static constexpr int NB_VOIX = 4;
  static constexpr uint32_t FREQUENCE_SORTIE = 48000;
  static constexpr float VITESSE_MAX = 4;

  // Démarre un son sur une voix (remplace celui qui y jouait) ; ignoré si le son est vide
  void jouer(int voix, const int16_t* donnees, uint32_t trames, uint32_t frequence, uint16_t canaux,
             float volume = 1, bool boucle = false);
  // Son encore en train d'arriver : nouvelle longueur disponible ; ouvert = une suite viendra
  // (rattrapée, la voix se tait et attend au lieu de s'arrêter)
  void allonger(int voix, uint32_t trames, bool ouvert);
  void regler(int voix, float volume, float vitesse);  // bornés à 0..1 et 0..VITESSE_MAX
  void arreter(int voix);
  void arreterTout();

  bool active(int voix) const;
  bool actif() const;  // au moins une voix joue
  float progression(int voix) const;  // 0..1 (0 si la voix ne joue pas)
  uint32_t position(int voix) const;  // échantillon du son en cours de lecture (0 si la voix ne joue pas)

  // Écrit `trames` trames stéréo (silence là où aucune voix ne joue) ; une voix sans boucle
  // s'arrête seule à la fin de son son
  void remplir(int16_t* sortie, size_t trames);

 private:
  struct Voix {
    const int16_t* donnees = nullptr;
    uint32_t trames = 0;
    uint16_t canaux = 1;
    uint64_t position = 0;  // trames, virgule fixe 32.16
    uint32_t pasBase = 0;   // frequence / 48 kHz, virgule fixe 16.16 (vitesse 1)
    uint32_t pas = 0;       // pasBase x vitesse
    int32_t gain = 0;       // volume x 256
    bool boucle = false;
    bool ouvert = false;
    bool active = false;
  };
  Voix voix_[NB_VOIX];
};

}  // namespace formats
