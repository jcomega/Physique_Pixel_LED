// Boutique des magasins d'AVENTURE : articles et prix, entrée par la zone devant la porte, icônes.
#pragma once

#include <cstdint>

#include "aventure_magasins.h"

namespace aventure {

enum class Article : uint8_t { COEUR, MUNITIONS, MEGA, BOUCLIER, MYSTERE };
constexpr int NB_ARTICLES = 5;
enum class Achat : uint8_t { OK, PAS_ASSEZ, INUTILE };  // inutile : déjà plein, rien n'est payé
enum class Surprise : uint8_t { COEUR, MUNITIONS, MEGA, BOUCLIER, PIECES };

int prixArticle(Article a);
const char* nomArticle(Article a);
bool surZone(const Magasin& m, float x, float y);
// Icône de 15 x 13 px centrée en (cx, cy) ; k = NB_ARTICLES : la sortie
void dessinerArticle(uint16_t* image, int largeur, int hauteur, int cx, int cy, int k);

// La boutique s'ouvre en arrivant sur la zone ; il faut en sortir pour qu'elle se rouvre
struct EntreeBoutique {
  bool armee = true;
  bool entre(bool dedans) {
    const bool ouvre = dedans && armee;
    armee = !dedans;
    return ouvre;
  }
};

}  // namespace aventure
