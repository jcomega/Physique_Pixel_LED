#pragma once
// Sons communs à tous les jeux (dossier /sons de la carte SD, liste dans PLAN.md § 2) et
// petites aides pour les jouer depuis la mémoire.
// sons::jouer() joue sur la voix 0 du mélangeur : il remplace le son précédent de cette voix ;
// les micros (écoute) se taisent pendant un son et reprennent seuls après.
#include "audio.h"

namespace noyau {
namespace sons {

constexpr const char* FLECHE = "/sons/menu_7_harpe.wav";  // flèches dans les menus et écrans de choix
constexpr const char* DE = "/sons/dice1.wav";           // lancer de dé (début seulement)
constexpr const char* VICTOIRE = "/sons/applause.wav";  // partie gagnée, classement
constexpr const char* ARRIVEE = "/sons/jingle_nes.wav"; // un joueur a fini son tour
constexpr const char* VALIDER = "/sons/valider.wav";    // jeu lancé depuis le menu (lu en flux)
constexpr uint32_t DUREE_DE_MS = 1500;                  // dice1.wav dure 4,1 s : on n'en joue que le début

// Charge un son dans l'arène si la carte SD est montée (sinon le son reste vide)
bool charger(const Stockage& stockage, Arene& arene, const char* chemin, Son& son);

// Joue un son chargé (rien s'il est vide) ; dureeMs > 0 : seulement le début
bool jouer(Audio& audio, const Son& son, uint32_t dureeMs = 0);

}  // namespace sons
}  // namespace noyau
