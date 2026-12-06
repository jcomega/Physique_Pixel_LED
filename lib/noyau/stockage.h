#pragma once
// Carte microSD du jeu : SD_MMC en mode 1 bit (réglages validés dans diag_sd), FAT32.
//
// IMPORTANT : monter() doit être appelé AVANT Ecran::demarrer() (validé ; l'ordre inverse
// n'a pas été testé).
// Une carte absente n'est pas une erreur fatale : estMontee() renvoie false et les autres
// fonctions échouent proprement (le jeu démarre quand même).
//
// Chemins : absolus ("/commun/sons/clic.wav") ou relatifs au dossier du jeu choisi par
// dossierJeu() ("niveaux/01.txt" -> "/jeux/<id>/niveaux/01.txt").
// Débits mesurés (écran PSRAM 8 bits + Wi-Fi) : lecture ≈ 2,9 Mo/s ; écriture d'un gros
// fichier ≈ 0,18 Mo/s -> pas de grosse écriture pendant une partie.
// Les fonctions n'allouent rien : la mémoire des lectures est fournie par l'appelant
// (en PSRAM pour les gros fichiers).
#include <Arduino.h>
#include <FS.h>

namespace noyau {

class Stockage {
 public:
  // Appelée par lister() pour chaque entrée du dossier (nom sans le chemin)
  using FonctionListe = void (*)(const char* nom, bool estDossier, size_t taille, void* contexte);

  // Monte la carte (broches de board_pins.h, passées par le programme). Retourne false si
  // la carte est absente ou illisible.
  bool monter(int brocheClk, int brocheCmd, int brocheD0);
  bool estMontee() const { return montee_; }
  uint64_t tailleCarte() const;  // en octets, 0 si non montée

  // Dossier de base des chemins relatifs, par exemple "/jeux/labyrinthe" ("" = racine)
  void dossierJeu(const char* dossier);

  bool existe(const char* chemin) const;
  size_t taille(const char* chemin) const;  // 0 si absent

  // Lit au plus tailleMax octets du fichier dans tampon ; retourne le nombre d'octets lus
  // (0 si erreur). Comparer avec taille() pour savoir si le fichier entier a été lu.
  size_t lire(const char* chemin, uint8_t* tampon, size_t tailleMax) const;

  // Ouvre un fichier en lecture, pour le lire petit à petit (sons lus en continu) ; fichier
  // vide (if (!f)) si absent. L'appelant le ferme avec close().
  fs::File ouvrir(const char* chemin) const;

  // Écrit (remplace) le fichier entier ; retourne false en cas d'erreur
  bool ecrire(const char* chemin, const uint8_t* donnees, size_t taille) const;

  // Parcourt le dossier ; retourne le nombre d'entrées, -1 si le dossier n'existe pas
  int lister(const char* dossier, FonctionListe fonction, void* contexte = nullptr) const;

 private:
  static constexpr size_t LONGUEUR_CHEMIN = 160;
  // Chemin complet dans un tampon fourni (pas de tampon partagé : appelable des 2 cœurs)
  bool completer(const char* chemin, char* sortie) const;

  bool montee_ = false;
  char dossier_[64] = "";
};

}  // namespace noyau
