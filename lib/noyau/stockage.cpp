#include "stockage.h"

#include <FS.h>
#include <SD_MMC.h>

namespace noyau {

bool Stockage::monter(int brocheClk, int brocheCmd, int brocheD0) {
  if (montee_) return true;
  if (!SD_MMC.setPins(brocheClk, brocheCmd, brocheD0)) return false;
  // Mode 1 bit (second argument = true), sans formatage automatique
  montee_ = SD_MMC.begin("/sdcard", true, false);
  return montee_;
}

uint64_t Stockage::tailleCarte() const { return montee_ ? SD_MMC.cardSize() : 0; }

void Stockage::dossierJeu(const char* dossier) {
  strlcpy(dossier_, dossier ? dossier : "", sizeof(dossier_));
  // Sans « / » final, pour joindre simplement
  const size_t n = strlen(dossier_);
  if (n > 0 && dossier_[n - 1] == '/') dossier_[n - 1] = '\0';
}

bool Stockage::completer(const char* chemin, char* sortie) const {
  if (!montee_ || !chemin || !chemin[0]) return false;
  int n;
  if (chemin[0] == '/') {
    n = snprintf(sortie, LONGUEUR_CHEMIN, "%s", chemin);
  } else {
    n = snprintf(sortie, LONGUEUR_CHEMIN, "%s/%s", dossier_, chemin);
  }
  return n > 0 && n < (int)LONGUEUR_CHEMIN;  // chemin trop long : refusé
}

bool Stockage::existe(const char* chemin) const {
  char complet[LONGUEUR_CHEMIN];
  return completer(chemin, complet) && SD_MMC.exists(complet);
}

size_t Stockage::taille(const char* chemin) const {
  char complet[LONGUEUR_CHEMIN];
  if (!completer(chemin, complet)) return 0;
  File f = SD_MMC.open(complet, FILE_READ);
  if (!f || f.isDirectory()) return 0;
  const size_t t = f.size();
  f.close();
  return t;
}

size_t Stockage::lire(const char* chemin, uint8_t* tampon, size_t tailleMax) const {
  char complet[LONGUEUR_CHEMIN];
  if (!tampon || tailleMax == 0 || !completer(chemin, complet)) return 0;
  File f = SD_MMC.open(complet, FILE_READ);
  if (!f || f.isDirectory()) return 0;
  const size_t lus = f.read(tampon, tailleMax);
  f.close();
  return lus;
}

fs::File Stockage::ouvrir(const char* chemin) const {
  char complet[LONGUEUR_CHEMIN];
  if (!completer(chemin, complet)) return fs::File();
  File f = SD_MMC.open(complet, FILE_READ);
  if (f && f.isDirectory()) {
    f.close();
    return fs::File();
  }
  return f;
}

bool Stockage::ecrire(const char* chemin, const uint8_t* donnees, size_t taille) const {
  char complet[LONGUEUR_CHEMIN];
  if (!completer(chemin, complet)) return false;
  File f = SD_MMC.open(complet, FILE_WRITE);
  if (!f) return false;
  const size_t ecrits = taille ? f.write(donnees, taille) : 0;
  f.close();
  return ecrits == taille;
}

int Stockage::lister(const char* dossier, FonctionListe fonction, void* contexte) const {
  char complet[LONGUEUR_CHEMIN];
  if (!completer(dossier, complet)) return -1;
  File d = SD_MMC.open(complet);
  if (!d || !d.isDirectory()) return -1;
  int nb = 0;
  for (File e = d.openNextFile(); e; e = d.openNextFile()) {
    if (fonction) fonction(e.name(), e.isDirectory(), e.size(), contexte);
    nb++;
    e.close();
  }
  d.close();
  return nb;
}

}  // namespace noyau
