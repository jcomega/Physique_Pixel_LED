#pragma once
// Aventure en cours gardée dans la NVS de la carte, espace « aventure », en un seul morceau (une coupure de courant
// laisse l'ancienne ou la nouvelle, jamais un mélange). Écrite seulement quand un cristal est gagné.
#include "aventure_gardes.h"
#include "aventure_quete.h"

aventure::Sauvegarde chargerAventure();  // absente ou absurde : rien à continuer
bool enregistrerAventure(const aventure::Sauvegarde& s);
// Lieux de la partie sauvegardée (~3 Ko) ; false : absents ou d'une autre taille
bool chargerLieux(aventure::LieuxGardes& g);
bool enregistrerLieux(const aventure::LieuxGardes& g);
// La bourse : les pièces restent d'une partie à l'autre
int chargerPieces();
bool enregistrerPieces(int pieces);
