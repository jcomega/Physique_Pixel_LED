#pragma once
// Fichiers de réglages .ini (config.ini, jeu.ini) : une paire « clé=valeur » par ligne.
//   # commentaire          (ligne commençant par # ou ;)
//   nom = Labyrinthe       (espaces autour de la clé et de la valeur ignorés)
//   volume=70
// Lignes vides et lignes sans « = » ignorées ; fins de ligne Windows et marque UTF-8 de
// début de fichier acceptées. Clés comparées sans tenir compte des majuscules ; si une clé
// est répétée, la dernière valeur l'emporte.
// Aucune allocation : le texte est découpé sur place. C++ pur, testé en native.
#include <cstddef>

namespace formats {

class LecteurIni {
 public:
  static constexpr size_t MAX_CLES = 32;

  // Analyse un texte terminé par '\0' (le lire avec un octet de plus pour le '\0').
  // Le texte est modifié (fins de clés et de valeurs remplacées par '\0') et doit rester
  // valable tant qu'on lit les valeurs. Retourne false s'il y a plus de MAX_CLES clés
  // (les suivantes sont ignorées).
  bool analyser(char* texte);

  size_t nombre() const { return nombre_; }
  const char* cle(size_t i) const { return i < nombre_ ? cles_[i] : nullptr; }
  const char* valeur(size_t i) const { return i < nombre_ ? valeurs_[i] : nullptr; }

  // Valeur de la clé, ou `defaut` si elle est absente (ou mal écrite pour entier/booleen)
  const char* texte(const char* cle, const char* defaut = "") const;
  long entier(const char* cle, long defaut) const;
  bool booleen(const char* cle, bool defaut) const;  // 1/0, oui/non, true/false, on/off

 private:
  const char* trouver(const char* cle) const;

  const char* cles_[MAX_CLES] = {};
  const char* valeurs_[MAX_CLES] = {};
  size_t nombre_ = 0;
};

// Outils communs aux formats texte
bool egalSansCasse(const char* a, const char* b);
bool lireEntier(const char* texte, long& valeur);  // tout le texte doit être un entier

}  // namespace formats
