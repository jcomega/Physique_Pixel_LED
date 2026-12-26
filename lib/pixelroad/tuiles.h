#pragma once
// Pixel Road : tuiles du décor (C++ pur, sans allocation, testé en native).
// Une tuile = l'image RGB565 d'une case du monde (CASE x CASE px) : sol et décor vus de
// dessus, en couleurs pleines. Calculer le sol pixel par pixel est long : on garde NB_TUILES
// tuiles autour de la caméra (fenêtre de 5 x 5 cases) et on les prépare par petits morceaux
// (quelques lignes à la fois), en commençant par celles vers lesquelles roule la voiture.
// Une tuile qu'il faut afficher tout de suite et qui n'est pas prête est finie d'un coup
// (exiger()). Le jeu alloue la mémoire (tailleMemoire()) une fois, dans l'arène.
//
// Étapes d'une tuile : lignes de sol 0 à COTE_SOL - 1 (une marge de 1 px autour de la case,
// pour voir les bords des routes et de l'eau), puis peinture (couleurs, bords, décor), elle
// aussi en petits morceaux (PeintureTuile) : d'un coup, elle prenait 15 à 30 ms sur l'ESP32.
#include <cstddef>
#include <cstdint>

#include "monde.h"

namespace pixelroad {

constexpr int RAYON_FENETRE = 2;                         // fenêtre de 5 x 5 cases
constexpr int NB_TUILES = (2 * RAYON_FENETRE + 1) * (2 * RAYON_FENETRE + 1);
constexpr int COTE_SOL = CASE + 2;                       // sol calculé avec 1 px de marge
constexpr int LIGNES_PAR_MORCEAU = 2;                    // lignes de sol par appel à avancer()

// Couleur RGB565
constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

// Eau animée : dans les tuiles, chaque pixel d'eau (hors rive) porte une couleur « repère »
// EAU_REPERE + phase (0 à 3, bandes de vagues). À l'assemblage de l'image, chaque repère est
// remplacé par une nuance d'eau qui change avec le temps : les vagues avancent sans refaire les tuiles
constexpr uint16_t EAU_REPERE = rgb565(40, 99, 96);  // 4 valeurs : bleu 12 à 15 (sur 31)
constexpr bool estEau(uint16_t c) { return (c & ~3u) == EAU_REPERE; }
// Nuances des 4 repères au temps t (secondes) : un cycle par seconde
void couleursEau(float t, uint16_t couleurs[4]);
// Copie n pixels d'une tuile en remplaçant les repères d'eau
void copierAvecEau(uint16_t* dest, const uint16_t* source, int n, const uint16_t couleurs[4]);

// Peint la case (i, j) dans pixels (CASE x CASE) à partir de son sol (COTE_SOL x COTE_SOL,
// marge comprise, valeurs de Sol) : couleurs du sol, bords, puis décor (tous les morceaux de
// PeintureTuile d'un coup) ; nuit : version de nuit (voir nuit.h)
void peindreTuile(const Monde& monde, int32_t i, int32_t j, const uint8_t* sols, uint16_t* pixels, bool nuit = false);

// Fenêtres des bâtiments (le jour) : la nuit, allumées ou éteintes (fenetreDeNuit())
constexpr uint16_t FENETRE_MAISON = rgb565(150, 200, 235), FENETRE_IMMEUBLE = rgb565(160, 196, 226);

// Peinture d'une case en petits morceaux (quelques ms au plus sur l'ESP32 chacun) : sol par bandes
// de LIGNES_PEINTES_PAR_MORCEAU lignes, ombres portées un objet à la fois (le sien et ceux des cases
// voisines en haut et à gauche), assombrissement, puis décor un objet à la fois, et la nuit toute
// la tuile passée en couleurs de nuit (sauf l'eau, animée à l'assemblage). Même résultat
// que d'un coup. sols et pixels doivent rester les mêmes jusqu'à la fin
constexpr int LIGNES_PEINTES_PAR_MORCEAU = 16;
class PeintureTuile {
 public:
  void commencer(const Monde& monde, int32_t i, int32_t j, bool nuit = false);
  // Un morceau ; true quand la tuile est finie
  bool morceau(const uint8_t* sols, uint16_t* pixels);
  bool pour(int32_t i, int32_t j) const { return etape_ != FINIE && i_ == i && j_ == j; }
  void abandonner() { etape_ = FINIE; }  // sa tuile est à refaire (place reprise, nouveau monde)

 private:
  enum Etape : uint8_t { SOL, OMBRES, ASSOMBRIR, DECOR, NUIT, FINIE };
  const Monde* monde_ = nullptr;
  bool nuit_ = false;
  int32_t i_ = 0, j_ = 0;
  Etape etape_ = FINIE;
  int ligne_ = 0;    // SOL : prochaine ligne
  int voisine_ = 0;  // OMBRES : case 0 à 3 (di, dj de -1 à 0)
  int objet_ = 0;    // OMBRES, DECOR : prochain objet de objets_
  int nbObjets_ = -1;  // objets_ de la case en cours (-1 : pas encore lus)
  Objet objets_[MAX_OBJETS];
  uint8_t masque_[CASE * CASE / 8];  // pixels à assombrir (chacun une seule fois)
};

// Trace de pneu (voir effets.h) : légère (neige, sable, dérapage hors route) ou gomme (route)
enum class GenreTrace : uint8_t { AUCUNE, LEGERE, GOMME };
// Marque un pixel du sol s s'il montre le sol nu (ni décor, ni ombre) : couleur fixe selon le sol
void marquerSol(uint16_t& pixel, Sol s, GenreTrace genre, bool nuit = false);
// Trace d'explosion (Arène Combat, LAVE RUSH) : assombrit ce pixel, à (dx, dy) du centre d'une trace de rayon r,
// vers un charbon (le sol se devine), sol et décor ; (gx, gy) = position du pixel pour le grain du bord. Jamais l'eau
void noircirPixel(uint16_t& pixel, int gx, int gy, int dx, int dy, int r);

class Tuiles {
 public:
  static size_t tailleMemoire();  // octets à fournir à initialiser()

  // memoire : tailleMemoire() octets alignés sur 4 (dans l'arène)
  void initialiser(const Monde* monde, void* memoire);
  void vider();  // nouveau monde : toutes les tuiles à refaire
  // Tuiles de nuit ou de jour (changer vide tout : à faire écran fixe, avant la manche)
  void nuit(bool nuit);
  bool nuit() const { return nuit_; }

  // Centre de la fenêtre (case de la caméra) : à donner à chaque image avant le reste
  void fenetre(int32_t ci, int32_t cj);

  // Image de la case (i, j) si elle est prête, sinon nullptr ; avecEau : elle contient des repères d'eau
  const uint16_t* pixels(int32_t i, int32_t j, bool* avecEau = nullptr) const;
  // Image de la case (i, j), finie tout de suite si besoin (nullptr seulement sans mémoire)
  const uint16_t* exiger(int32_t i, int32_t j);

  // Prépare un petit morceau de la tuile la plus utile de la fenêtre (la plus proche du point
  // visé (vx, vy), en px du monde). false : toute la fenêtre est déjà prête
  bool avancer(float vx, float vy);

  // Trace de pneu au pixel (x, y) du monde, si sa tuile est prête et que le pixel est du sol
  // nu (pas du décor, d'une ombre ni de l'eau) : couleur fixe selon le sol, repasser ne change rien
  void marquer(float x, float y, GenreTrace genre);
  // Trace d'explosion de rayon r px autour de (x, y) du monde (noircirPixel), dans les tuiles prêtes
  void noircir(float x, float y, int r);
  // Cactus (ou buisson, arbre : AVENTURE) de centre (x, y) écrasé : peint aplati, et le reste quand sa tuile est repeinte
  // (les MAX_ECRASES derniers ; vider() les oublie)
  void ecraser(float x, float y, TypeObjet type = TypeObjet::CACTUS);
  static constexpr int MAX_ECRASES = 192;
  // Maison écroulée (AVENTURE) : toit, façade et ombre remplacés par le sol et des gravats ; gardé comme un cactus écrasé
  void ruiner(const Objet& maison);
  static constexpr int MAX_RUINES = 96;

  uint32_t nbFinies() const { return nbFinies_; }  // tuiles terminées depuis initialiser()

 private:
  static constexpr int16_t LIBRE = -1;
  static constexpr int16_t PRETE = COTE_SOL + 1;  // etape : 0..COTE_SOL-1 lignes, COTE_SOL peinture
  struct Tuile {
    int32_t i, j;
    int16_t etape;
    bool eau;  // contient des repères d'eau (à remplacer à l'assemblage)
    uint8_t sols[COTE_SOL * COTE_SOL];
    uint16_t pixels[CASE * CASE];
  };

  Tuile* trouver(int32_t i, int32_t j) const;
  Tuile* place(int32_t i, int32_t j);  // emplacement pour (i, j) : libre ou hors de la fenêtre
  bool dansFenetre(int32_t i, int32_t j) const;
  void morceau(Tuile& t);              // une étape (quelques lignes de sol ou un morceau de peinture)
  void peindreEcrase(float x, float y, TypeObjet type);
  void reprendreEcrases(const Tuile& t);
  void peindreRuine(const Objet& maison);

  const Monde* monde_ = nullptr;
  bool nuit_ = false;
  ZoneSol zone_;  // sol de la tuile en cours (préparé une fois pour toute la tuile)
  // Peinture en cours : finie avant d'en commencer une autre (avancer() la reprend d'abord) ;
  // exiger() d'une autre tuile la peint d'un coup à part
  PeintureTuile peinture_;
  Tuile* tuiles_ = nullptr;
  int32_t ci_ = 0, cj_ = 0;
  uint32_t nbFinies_ = 0;
  float ecrasesX_[MAX_ECRASES] = {}, ecrasesY_[MAX_ECRASES] = {};
  TypeObjet ecrasesType_[MAX_ECRASES] = {};
  int nbEcrases_ = 0, prochainEcrase_ = 0;
  Objet ruines_[MAX_RUINES];
  int nbRuines_ = 0, prochaineRuine_ = 0;
};

}  // namespace pixelroad
