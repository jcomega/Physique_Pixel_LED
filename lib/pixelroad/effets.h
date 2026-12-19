#pragma once
// Pixel Road : traces de pneus et poussière (C++ pur, sans allocation, testé en native).
// Traces : peintes dans les tuiles du décor (Tuiles::marquer), elles restent tant que la tuile
// est en mémoire ; toujours sur les sols meubles (neige, sable, terre, chemin, champ), plus
// marquées en dérapant ; sur l'herbe en dérapant ; gomme sur la route et le béton dans les
// virages serrés à vive allure et en freinant fort. Poussière : quelques particules derrière la voiture (tableau
// fixe), couleur selon le sol, dessinées à chaque image par le jeu.
#include <cmath>
#include <cstdint>

#include "tuiles.h"
#include "voiture.h"

namespace pixelroad {

// px/s de travers : la voiture dérape (mesuré avec conduire(), volant à fond à pleine vitesse :
// ~3,8 sur la route, 8 à 14 sur l'herbe, les chemins et la terre, ~50 sur la glace)
constexpr float DERAPAGE_ROUTE = 3;
constexpr float DERAPAGE_TRACE = 6;
constexpr float FREINAGE_TRACE = 30;   // px/s : freiner fort au-dessus de cette vitesse marque
constexpr float ROUE_ARRIERE = 4.5f;   // px derrière le centre
constexpr float ECART_ROUES = 2.2f;    // px de chaque côté de l'axe

struct Roues {
  float gx, gy, dx, dy;  // roues arrière gauche et droite (px du monde)
};
Roues rouesArriere(const Voiture& v);

bool derape(const Voiture& v, const Commande& c, Sol sol);  // dérapage (seuil selon le sol) ou freinage fort
// Trace laissée sur ce sol (voir en haut) ; jamais sur l'eau ni les ponts, ni à l'arrêt
GenreTrace trace(const Voiture& v, const Commande& c, Sol sol);

// Dessine les traces des roues arrière entre la position précédente et l'actuelle
class Traces {
 public:
  void oublier() { valide_ = false; }  // dépannage, nouveau tour : pas de trait depuis l'ancienne place
  void avancer(const Voiture& v, const Commande& c, Sol sol, Tuiles& tuiles);
  // Pareil ailleurs que dans des tuiles : marquer(x, y, genre) est appelée pour chaque point
  template <class Marquer>
  void avancer(const Voiture& v, const Commande& c, Sol sol, Marquer marquer) {
    const Roues r = rouesArriere(v);
    const GenreTrace g = trace(v, c, sol);
    if (g != GenreTrace::AUCUNE && valide_) {
      // Trait depuis la position précédente, par pas d'un demi-pixel (au plus 8 px : saut = rien)
      const float ex = r.gx - avant_.gx, ey = r.gy - avant_.gy;
      const float d = sqrtf(ex * ex + ey * ey);
      if (d < 8) {
        const int pas = 1 + (int)(d * 2);
        for (int k = 1; k <= pas; k++) {
          const float t = (float)k / pas;
          marquer(avant_.gx + ex * t, avant_.gy + ey * t, g);
          marquer(avant_.dx + (r.dx - avant_.dx) * t, avant_.dy + (r.dy - avant_.dy) * t, g);
        }
      }
    }
    avant_ = r;
    valide_ = true;
  }

 private:
  Roues avant_{};
  bool valide_ = false;
};

struct Particule {
  float x, y, vx, vy;
  float age, duree;  // s
  uint16_t couleur;
};

// Textes des bonus (« +3s +2 », « -2s ») : apparaissent à un endroit du monde, montent de
// MONTEE_ANNONCE px et disparaissent après DUREE_ANNONCE_S
constexpr float DUREE_ANNONCE_S = 0.8f;
constexpr float MONTEE_ANNONCE = 12;

struct Annonce {
  float x, y;  // px du monde (y monte avec l'âge)
  float age;   // s
  uint16_t couleur;
  char texte[12];
};

class Annonces {
 public:
  static constexpr int MAX = 6;
  void vider() { n_ = 0; }
  void ajouter(float x, float y, const char* texte, uint16_t couleur);  // plein : la plus vieille part
  void actualiser(float dt);
  int nombre() const { return n_; }
  const Annonce& annonce(int k) const { return a_[k]; }

 private:
  Annonce a_[MAX];
  int n_ = 0;
};

class Poussiere {
 public:
  static constexpr int MAX = 32;
  void vider() { n_ = 0; }
  // Particules nées pendant dt derrière la voiture, selon le sol et le dérapage
  void emettre(const Voiture& v, Sol sol, bool derapage, float dt);
  void actualiser(float dt);  // avancent, ralentissent, meurent
  int nombre() const { return n_; }
  const Particule& particule(int k) const { return p_[k]; }
  // Dans une image dont le coin haut gauche est au point (ox, oy) du monde
  void dessiner(uint16_t* image, int largeur, int hauteur, int32_t ox, int32_t oy) const;

 private:
  void ajouter(float x, float y, float vx, float vy, float duree, uint16_t couleur);
  float hasard();  // 0 à 1

  Particule p_[MAX];
  int n_ = 0;
  float reste_ = 0;  // fraction de particule à émettre
  uint32_t hasard_ = 12345;
};

}  // namespace pixelroad
