#pragma once
// Court-Circuit : effets sonores composés pour ce jeu et calculés en mémoire au
// lancement (aucun fichier sur la carte SD ; musiques : musique.h). C++ pur, testé en native.
// Petit synthétiseur de son « puce » : ondes carrées, triangle et bruit. 16 bits, mono.
#include <cstdint>

namespace courtcircuit {

constexpr uint32_t FREQUENCE_SONS = 16000;

enum class Effet : uint8_t {
  DEPLACE, TOURNE, POSE, GRILLE, CHAINE, ECLAIR, RESISTANCES, CHARGE, DEPART, GAGNE, PERDU,
  BIP, BIP_DEPART,  // décompte façon course : un bip par chiffre, puis un long plus aigu (Arène Combat)
  VIDE,             // clic-clac sec : plus de munitions (Arène Combat)
  NB
};

uint32_t tramesSon(Effet effet);                  // nombre d'échantillons
void synthetiser(Effet effet, int16_t* sortie);   // écrit tramesSon(effet) échantillons

}  // namespace courtcircuit
