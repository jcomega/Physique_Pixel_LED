#pragma once
// Réglages généraux (lib/reglages) gardés dans la mémoire NVS de la carte, espace « pixel »
// (le même que le dernier jeu du menu) : fonctionne sans carte SD. Lus au démarrage,
// écrits en quittant l'écran Réglages (pas à chaque changement, pour ménager la flash).
#include "reglages.h"

namespace noyau {

void chargerReglages(reglages::Reglages& r);           // absent ou hors bornes : valeur par défaut
bool enregistrerReglages(const reglages::Reglages& r);

}  // namespace noyau
