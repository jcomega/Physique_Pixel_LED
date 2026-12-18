#pragma once
// Court-Circuit : musique et effets sonores composés pour ce jeu et calculés en mémoire au
// lancement (aucun fichier sur la carte SD). C++ pur, testé en native.
// Petit synthétiseur de son « puce » : ondes carrées, triangle et bruit. 16 bits, mono.
#include <cstdint>

namespace courtcircuit {

constexpr uint32_t FREQUENCE_SONS = 16000;

enum class Effet : uint8_t {
  DEPLACE, TOURNE, POSE, GRILLE, CHAINE, ECLAIR, RESISTANCES, CHARGE, DEPART, GAGNE, PERDU,
  MUSIQUE,  // boucle de 16 mesures
  NB
};

uint32_t tramesSon(Effet effet);                  // nombre d'échantillons
void synthetiser(Effet effet, int16_t* sortie);   // écrit tramesSon(effet) échantillons

}  // namespace courtcircuit
