#pragma once
// Envoi de fichiers depuis le Mac (C++ pur, testé en native) : chemins acceptés et lignes du cache
// d'empreintes que la carte garde sur chaque zone (/.empreintes : taille, date, MD5 par fichier,
// pour ne pas relire toute la carte à chaque comparaison). Utilisé par lib/noyau/envoi_fichiers.
#include <cstddef>
#include <cstdint>

namespace fichiers {

constexpr size_t LONGUEUR_CHEMIN = 150;  // octets, sans le '\0'
constexpr size_t LONGUEUR_MD5 = 32;      // en hexadécimal

// Chemin absolu envoyé par le Mac : commence par '/', pas de « .. », pas de '\', pas de « // »,
// pas de caractère de contrôle, pas de '/' final, pas de nom caché (commençant par '.') :
// le cache et les dossiers du système ne peuvent pas être écrasés
bool cheminValide(const char* chemin);

// Entrées ignorées pendant le parcours de la carte : noms cachés, dossier du système, fichiers
// provisoires d'un envoi interrompu (« .tmp »)
bool ignorer(const char* nom);

struct Empreinte {
  char chemin[LONGUEUR_CHEMIN + 1] = "";
  uint32_t taille = 0;
  uint32_t date = 0;  // date de dernière écriture (secondes), 0 si inconnue
  char md5[LONGUEUR_MD5 + 1] = "";
};

// Ligne du cache : « taille<TAB>date<TAB>md5<TAB>chemin » (sans fin de ligne). false si invalide
bool lireLigne(const char* ligne, Empreinte& e);
// Écrit la ligne (avec '\n') dans sortie ; retourne sa longueur, 0 si la place manque
size_t ecrireLigne(const Empreinte& e, char* sortie, size_t place);

}  // namespace fichiers
