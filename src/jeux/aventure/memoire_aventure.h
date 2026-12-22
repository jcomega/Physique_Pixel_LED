#pragma once
// Aventure en cours gardée dans la NVS de la carte, espace « aventure », en un seul morceau (une coupure de courant
// laisse l'ancienne ou la nouvelle, jamais un mélange). Écrite seulement quand un cristal est gagné.
#include "aventure_quete.h"

aventure::Sauvegarde chargerAventure();  // absente ou absurde : rien à continuer
bool enregistrerAventure(const aventure::Sauvegarde& s);
