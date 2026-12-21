#include "fichiers.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace fichiers {

bool cheminValide(const char* chemin) {
  if (!chemin || chemin[0] != '/') return false;
  const size_t n = strlen(chemin);
  if (n < 2 || n > LONGUEUR_CHEMIN || chemin[n - 1] == '/') return false;
  for (size_t i = 0; i < n; i++) {
    const unsigned char c = (unsigned char)chemin[i];
    if (c < 0x20 || c == 0x7F || c == '\\') return false;
    if (c == '/') {
      if (chemin[i + 1] == '/' || chemin[i + 1] == '.') return false;  // « // », nom caché, « .. »
    }
  }
  return true;
}

bool ignorer(const char* nom) {
  if (!nom || !nom[0] || nom[0] == '.') return true;
  if (strcmp(nom, "System Volume Information") == 0) return true;
  const size_t n = strlen(nom);
  return n >= 4 && strcmp(nom + n - 4, ".tmp") == 0;
}

bool lireLigne(const char* ligne, Empreinte& e) {
  if (!ligne) return false;
  char* fin = nullptr;
  const unsigned long taille = strtoul(ligne, &fin, 10);
  if (fin == ligne || *fin != '\t') return false;
  const char* p = fin + 1;
  const unsigned long date = strtoul(p, &fin, 10);
  if (fin == p || *fin != '\t') return false;
  p = fin + 1;
  for (size_t i = 0; i < LONGUEUR_MD5; i++) {
    const char c = p[i];
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
  }
  if (p[LONGUEUR_MD5] != '\t') return false;
  const char* chemin = p + LONGUEUR_MD5 + 1;
  if (!cheminValide(chemin)) return false;
  e.taille = (uint32_t)taille;
  e.date = (uint32_t)date;
  memcpy(e.md5, p, LONGUEUR_MD5);
  e.md5[LONGUEUR_MD5] = '\0';
  strncpy(e.chemin, chemin, LONGUEUR_CHEMIN);
  e.chemin[LONGUEUR_CHEMIN] = '\0';
  return true;
}

size_t ecrireLigne(const Empreinte& e, char* sortie, size_t place) {
  const int n = snprintf(sortie, place, "%lu\t%lu\t%s\t%s\n", (unsigned long)e.taille, (unsigned long)e.date, e.md5,
                         e.chemin);
  return (n > 0 && (size_t)n < place) ? (size_t)n : 0;
}

}  // namespace fichiers
