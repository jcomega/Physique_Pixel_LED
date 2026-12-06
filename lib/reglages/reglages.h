#pragma once
// Réglages généraux (étape 9 du PLAN) : valeurs, bornes, pas, valeurs par défaut.
// C++ pur, sans allocation : testé sur le Mac (pio test -e native). L'enregistrement dans la
// mémoire NVS de la carte est dans lib/noyau/memoire_reglages.h.
//
// Toutes les valeurs sont des entiers :
//   luminosité  16 à 255 (pas de 16, défaut 200), affichée en %
//   volume      40 à 90 % (pas de 5, défaut 70)
//   sensibilité 50 à 200 % de l'inclinaison (pas de 10, défaut 100) : vitesse des billes
//   secousse    15 à 60 centièmes de g (pas de 5, défaut 30) : seuil de détection
#include <cstddef>
#include <cstdint>

namespace reglages {

enum Champ : uint8_t { LUMINOSITE, VOLUME, SENSIBILITE, SECOUSSE, NB_CHAMPS };

struct Bornes {
  int mini, maxi, pas, defaut;
};
const Bornes& bornes(Champ champ);
const char* nom(Champ champ);  // en majuscules sans accent, pour l'écran ("LUMINOSITE")
const char* cle(Champ champ);  // clé courte pour la mémoire NVS ("lum")

struct Reglages {
  Reglages();  // valeurs par défaut

  int valeur(Champ champ) const { return champ < NB_CHAMPS ? valeurs_[champ] : 0; }
  void fixer(Champ champ, int valeur);  // hors des bornes (ex. mémoire abîmée) : valeur par défaut
  // Un pas vers le haut (sens > 0) ou le bas, sur les multiples du pas, sans sortir des bornes
  void ajuster(Champ champ, int sens);

  uint8_t luminosite() const { return (uint8_t)valeurs_[LUMINOSITE]; }   // 16..255
  uint8_t volume() const { return (uint8_t)valeurs_[VOLUME]; }           // 40..90
  float sensibilite() const { return valeurs_[SENSIBILITE] / 100.0f; }   // 0,5..2
  float seuilSecousse() const { return valeurs_[SECOUSSE] / 100.0f; }    // en g

  // Valeur lisible : "78 %", "70 %", "100 %", "0,30 G"
  void formater(Champ champ, char* sortie, size_t taille) const;

 private:
  int valeurs_[NB_CHAMPS];
};

}  // namespace reglages
