#include "ini.h"

#include <cerrno>
#include <cstdlib>
#include <cstring>

namespace formats {

namespace {
bool estEspace(char c) { return c == ' ' || c == '\t' || c == '\r'; }
char minuscule(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c; }

// Retire les espaces en début et fin du morceau [debut, fin) ; écrit le '\0' final
char* nettoyer(char* debut, char* fin) {
  while (debut < fin && estEspace(*debut)) debut++;
  while (fin > debut && estEspace(fin[-1])) fin--;
  *fin = '\0';
  return debut;
}
}  // namespace

bool egalSansCasse(const char* a, const char* b) {
  if (!a || !b) return false;
  while (*a && *b && minuscule(*a) == minuscule(*b)) {
    a++;
    b++;
  }
  return *a == '\0' && *b == '\0';
}

bool lireEntier(const char* texte, long& valeur) {
  if (!texte || !*texte) return false;
  char* fin = nullptr;
  errno = 0;
  const long v = strtol(texte, &fin, 10);
  if (errno != 0 || *fin != '\0') return false;
  valeur = v;
  return true;
}

bool LecteurIni::analyser(char* texte) {
  nombre_ = 0;
  if (!texte) return false;
  // Marque UTF-8 ajoutée par certains éditeurs (Bloc-notes)
  if ((unsigned char)texte[0] == 0xEF && (unsigned char)texte[1] == 0xBB && (unsigned char)texte[2] == 0xBF)
    texte += 3;

  bool complet = true;
  char* ligne = texte;
  while (*ligne) {
    char* finLigne = strchr(ligne, '\n');
    char* suivante = finLigne ? finLigne + 1 : ligne + strlen(ligne);
    if (!finLigne) finLigne = suivante;  // dernière ligne, sans retour à la ligne

    char* debut = ligne;
    while (debut < finLigne && estEspace(*debut)) debut++;
    char* egal = static_cast<char*>(memchr(debut, '=', finLigne - debut));
    const bool commentaire = debut < finLigne && (*debut == '#' || *debut == ';');
    if (egal && !commentaire && egal > debut) {
      if (nombre_ < MAX_CLES) {
        // La valeur d'abord : son '\0' final remplace le '\n' (ou le '\0' du texte)
        valeurs_[nombre_] = nettoyer(egal + 1, finLigne);
        cles_[nombre_] = nettoyer(debut, egal);
        if (*cles_[nombre_]) nombre_++;
      } else {
        complet = false;
      }
    }
    ligne = suivante;
  }
  return complet;
}

const char* LecteurIni::trouver(const char* cle) const {
  for (size_t i = nombre_; i > 0; i--) {  // la dernière l'emporte
    if (egalSansCasse(cles_[i - 1], cle)) return valeurs_[i - 1];
  }
  return nullptr;
}

const char* LecteurIni::texte(const char* cle, const char* defaut) const {
  const char* v = trouver(cle);
  return v ? v : defaut;
}

long LecteurIni::entier(const char* cle, long defaut) const {
  long v;
  return lireEntier(trouver(cle), v) ? v : defaut;
}

bool LecteurIni::booleen(const char* cle, bool defaut) const {
  const char* v = trouver(cle);
  if (!v) return defaut;
  static const char* const vrais[] = {"1", "oui", "true", "on", "vrai"};
  static const char* const faux[] = {"0", "non", "false", "off", "faux"};
  for (const char* t : vrais)
    if (egalSansCasse(v, t)) return true;
  for (const char* t : faux)
    if (egalSansCasse(v, t)) return false;
  return defaut;
}

}  // namespace formats
