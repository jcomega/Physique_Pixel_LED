#include "niveau.h"

#include <cstring>

#include "ini.h"

namespace formats {

namespace {
bool estEspace(char c) { return c == ' ' || c == '\t' || c == '\r'; }

// Coupe la ligne commençant en `ligne` (remplace le '\n' par '\0', retire le '\r' final)
// et retourne le début de la ligne suivante (nullptr à la fin du texte)
char* couperLigne(char* ligne) {
  char* fin = strchr(ligne, '\n');
  char* suivante = nullptr;
  if (fin) {
    *fin = '\0';
    suivante = fin + 1;
  } else {
    fin = ligne + strlen(ligne);
  }
  if (fin > ligne && fin[-1] == '\r') fin[-1] = '\0';
  return suivante;
}
}  // namespace

bool Niveau::analyser(char* texte) {
  largeur_ = hauteur_ = 0;
  nombreCles_ = 0;
  if (!texte) return false;
  if ((unsigned char)texte[0] == 0xEF && (unsigned char)texte[1] == 0xBB && (unsigned char)texte[2] == 0xBF)
    texte += 3;  // marque UTF-8

  // 1. Commentaires et lignes vides, puis en-tête (lignes contenant « = »)
  char* ligne = texte;
  bool enTete = false;
  while (ligne) {
    // Nature de la ligne, sans la modifier (si c'est la grille, elle est coupée plus bas)
    char* debut = ligne;
    while (estEspace(*debut)) debut++;
    const size_t longueur = strcspn(debut, "\n");
    const bool commentaire = !enTete && (*debut == '#' || *debut == ';');
    const bool aEgal = !commentaire && memchr(debut, '=', longueur) != nullptr;
    if (!aEgal && enTete) break;  // première ligne de la grille
    char* suivante = couperLigne(ligne);
    if (commentaire) {
      // ignorée
    } else if (aEgal) {
      enTete = true;
      // Paires « clé=valeur » séparées par des espaces
      char* p = debut;
      while (*p) {
        while (estEspace(*p)) p++;
        if (!*p) break;
        char* mot = p;
        while (*p && !estEspace(*p)) p++;
        if (*p) *p++ = '\0';
        char* egal = strchr(mot, '=');
        if (!egal || egal == mot) return false;  // mot sans « = » dans l'en-tête
        *egal = '\0';
        if (nombreCles_ >= MAX_CLES) return false;
        cles_[nombreCles_] = mot;
        valeurs_[nombreCles_] = egal + 1;
        nombreCles_++;
      }
    } else if (*debut) {
      return false;  // texte avant l'en-tête qui n'est pas un commentaire
    }
    ligne = suivante;
  }

  const long l = entier("largeur", 0), h = entier("hauteur", 0);
  if (l < 1 || l > TAILLE_MAX || h < 1 || h > TAILLE_MAX) return false;

  // 2. La grille : exactement h lignes de l caractères
  for (long y = 0; y < h; y++) {
    if (!ligne) return false;  // grille trop courte
    char* suivante = couperLigne(ligne);
    if ((long)strlen(ligne) != l) return false;
    lignes_[y] = ligne;
    ligne = suivante;
  }
  largeur_ = (int)l;
  hauteur_ = (int)h;
  return true;
}

char Niveau::cellule(int x, int y) const {
  if (x < 0 || y < 0 || x >= largeur_ || y >= hauteur_) return '\0';
  return lignes_[y][x];
}

long Niveau::entier(const char* cle, long defaut) const {
  for (size_t i = nombreCles_; i > 0; i--) {
    long v;
    if (egalSansCasse(cles_[i - 1], cle)) return lireEntier(valeurs_[i - 1], v) ? v : defaut;
  }
  return defaut;
}

}  // namespace formats
