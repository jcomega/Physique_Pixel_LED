#pragma once
// Niveaux et plateaux en texte : une grille, un caractère = une case.
//
//   # légende : # mur, . vide, S départ, E arrivée      <- commentaires (avant l'en-tête)
//   largeur=16 hauteur=16 case=8                        <- en-tête : paires clé=valeur
//   ################                                    <- la grille commence juste après
//   #S.....#.......#
//   ...
//
// Avant l'en-tête : lignes vides et commentaires (# ou ;). L'en-tête tient sur une ou
// plusieurs lignes contenant « = » (paires séparées par des espaces) ; largeur et hauteur
// (1 à 128) sont obligatoires, les autres clés (case…) sont libres pour le jeu. La grille
// commence à la première ligne qui suit l'en-tête : exactement `hauteur` lignes de
// `largeur` caractères (un # y est un caractère de case, pas un commentaire). Ce qui suit
// la grille est ignoré. La signification des caractères est choisie par le jeu ; seul « = »
// est interdit comme caractère de case (il marque l'en-tête).
// Aucune allocation : le texte est découpé sur place. C++ pur, testé en native.
#include <cstddef>

namespace formats {

class Niveau {
 public:
  static constexpr int TAILLE_MAX = 128;  // cases par côté (une case = au moins 1 pixel)
  static constexpr size_t MAX_CLES = 8;

  // Analyse un texte terminé par '\0', modifié sur place et qui doit rester valable tant
  // qu'on lit le niveau. Retourne false si l'en-tête ou la grille est incorrect(e).
  bool analyser(char* texte);

  int largeur() const { return largeur_; }
  int hauteur() const { return hauteur_; }

  // Caractère de la case (x de 0 à largeur - 1, y de 0 à hauteur - 1) ; '\0' hors grille
  char cellule(int x, int y) const;

  // Valeur entière d'une clé de l'en-tête (ex. "case"), ou `defaut`
  long entier(const char* cle, long defaut) const;

 private:
  const char* lignes_[TAILLE_MAX] = {};
  const char* cles_[MAX_CLES] = {};
  const char* valeurs_[MAX_CLES] = {};
  size_t nombreCles_ = 0;
  int largeur_ = 0;
  int hauteur_ = 0;
};

}  // namespace formats
