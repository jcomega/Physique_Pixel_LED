#pragma once
// Appels à l'API Mistral par la carte elle-même (HTTPS, certificats d'ESP-IDF), sans bloquer le
// jeu : le travail se fait dans une tâche du cœur 0, le jeu regarde etat() à chaque image.
// Une question à la fois. Les tampons (PSRAM) sont à ce module, pas dans l'arène : quitter le jeu
// pendant un appel est sans risque. La carte doit être reliée au Wi-Fi de la maison.
// Une question = transcription de la voix (Voxtral), réponse (Mistral Small) avec les échanges
// précédents, puis voix de la réponse (Voxtral TTS). La connexion est gardée ouverte d'un appel à l'autre (fermer() à la sortie).
#include <Arduino.h>

#include "audio.h"

namespace noyau {
namespace mistral {

enum class Etat : uint8_t { Libre, EnCours, Fait, Echec };

// Lance la question (voix copiée). false : déjà occupé, clé vide ou mémoire insuffisante.
bool demander(const char* cle, const int16_t* voix, uint32_t echantillons, uint32_t frequence);
Etat etat();
bool entendu();  // la question est comprise : question() est lisible, la réponse arrive
const char* question();  // UTF-8
bool repondu();          // la réponse écrite est lisible : reponse() ; la voix arrive
const char* reponse();   // UTF-8
// Voix de la réponse, lisible dès ses premiers morceaux (Audio::jouerFlux) : son.trames = déjà là ;
// gardée jusqu'à la question suivante. false tant qu'il n'y en a pas (ou si elle a échoué)
bool voix(Son& son);
uint32_t voixTrames();  // reçues jusqu'ici
const char* erreur();    // quand Echec : motif court sans accent (21 caractères au plus)
void oublier();          // nouvelle conversation
void fermer();           // rend la mémoire de la connexion (après l'appel en cours, s'il y en a un)

}  // namespace mistral
}  // namespace noyau
