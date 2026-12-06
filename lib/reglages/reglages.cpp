#include "reglages.h"

#include <cstdio>

namespace reglages {

namespace {
const Bornes BORNES[NB_CHAMPS] = {
    {16, 255, 16, 200},  // luminosité
    {40, 90, 5, 70},     // volume (en dessous de 40 % on n'entend presque rien)
    {50, 200, 10, 100},  // sensibilité
    {15, 60, 5, 30},     // secousse (centièmes de g)
};
const char* const NOMS[NB_CHAMPS] = {"LUMINOSITE", "VOLUME", "SENSIBILITE", "SECOUSSE"};
const char* const CLES[NB_CHAMPS] = {"lum", "vol", "sens", "sec"};
}  // namespace

const Bornes& bornes(Champ champ) { return BORNES[champ < NB_CHAMPS ? champ : 0]; }
const char* nom(Champ champ) { return champ < NB_CHAMPS ? NOMS[champ] : "?"; }
const char* cle(Champ champ) { return champ < NB_CHAMPS ? CLES[champ] : "?"; }

Reglages::Reglages() {
  for (int i = 0; i < NB_CHAMPS; i++) valeurs_[i] = BORNES[i].defaut;
}

void Reglages::fixer(Champ champ, int valeur) {
  if (champ >= NB_CHAMPS) return;
  const Bornes& b = BORNES[champ];
  valeurs_[champ] = (valeur < b.mini || valeur > b.maxi) ? b.defaut : valeur;
}

void Reglages::ajuster(Champ champ, int sens) {
  if (champ >= NB_CHAMPS || sens == 0) return;
  const Bornes& b = BORNES[champ];
  const int v = valeurs_[champ];
  int n;
  if (sens > 0) {
    n = (v / b.pas + 1) * b.pas;  // multiple du pas suivant
    if (n > b.maxi) n = b.maxi;
  } else {
    n = ((v + b.pas - 1) / b.pas - 1) * b.pas;  // multiple du pas précédent
    if (n < b.mini) n = b.mini;
  }
  valeurs_[champ] = n;
}

void Reglages::formater(Champ champ, char* sortie, size_t taille) const {
  const int v = valeur(champ);
  switch (champ) {
    case LUMINOSITE:
      snprintf(sortie, taille, "%d %%", (v * 100 + 127) / 255);
      break;
    case SECOUSSE:
      snprintf(sortie, taille, "%d,%02d G", v / 100, v % 100);
      break;
    default:
      snprintf(sortie, taille, "%d %%", v);
      break;
  }
}

}  // namespace reglages
