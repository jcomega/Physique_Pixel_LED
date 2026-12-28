#pragma once
// AVENTURE : la lave (C++ pur, sans allocation, testé en native).
// Grille de cases de 8 px posée sur le monde de Pixel Road : on ne garde que la fenêtre de
// N x N cases autour du tank (tableau circulaire), ce qui en sort est oublié.
// Elle reste autour d'un lieu (celui du cristal) :
//   CALME    : pas de lave.
//   GARDE    : les murs du parcours (aventure_parcours.h), immobiles. Remis à mesure qu'ils entrent dans la fenêtre.
//   EVEILLEE : le cristal est pris. La lave gagne ses voisines et jaillit autour du tank, de plus en plus vite,
//              sans jamais dépasser RAYON_ZONE px autour du lieu. Chaque case est annoncée (elle clignote).
//              Forteresse : elle reste dans l'enceinte et ne va jamais dans le couloir qui mène au pont.
//              Elle le reste jusqu'à ce que le cristal soit déposé à la base.
//   ETEINTE  : le cristal est gagné. Elle disparaît peu à peu, puis CALME.
// Désert : des jets de lave autour du tank (jaillir()), annoncés plus longtemps, qui s'éteignent seuls après
// DUREE_JET_S. Jamais tout près du tank ni dans la zone du lieu : son parcours suffit.
// Elle recouvre tout, ponts compris, sauf l'eau (une case au bord de l'eau peut brûler).
#include <cstdint>

#include "monde.h"

namespace aventure {

struct Parcours;
class Cratere;

constexpr int TAILLE_LAVE = 8;        // px par case
constexpr float PAS_LAVE_S = 0.1f;
constexpr float DUREE_MONTEE_S = 15;  // force maximale après ce temps de réveil
constexpr float FOYER_MIN = 48, FOYER_MAX = 88;  // px : distance d'un nouveau foyer au tank
constexpr float RAYON_ZONE = 200;                     // px : la lave réveillée ne va pas plus loin

constexpr float ANNONCE_JET_S = 1.2f, DUREE_JET_S = 3, ENTRE_JETS_S = 1.3f;
constexpr float ANNONCE_MONTEE_S = 1.5f;
constexpr float JET_MIN = 34, JET_MAX = 80;  // px : distance au tank

enum class ModeLave : uint8_t { CALME, GARDE, EVEILLEE, ETEINTE };

class Lave {
 public:
  static constexpr int N = 64;  // cases de côté : 512 px
  enum Etat : uint8_t { RIEN, EAU, ANNONCEE, BRULANTE };

  void commencer(uint32_t graine, float x, float y);
  // Plus d'autre lave ; parcours : à garder valable ; pontLeve : la lave des douves passe aussi à la place du pont
  void garder(float sx, float sy, const Parcours& parcours, bool pontLeve = false);
  void baisserPont();
  void eveiller();
  void eteindre();
  ModeLave mode() const { return mode_; }
  // (x, y) : tank, (vx, vy) : sa vitesse (les foyers naissent plutôt devant)
  void actualiser(float dt, const pixelroad::Monde& monde, float x, float y, float vx, float vy);

  // À chaque image tant que le tank est dans le désert : un jet de temps en temps
  // volcan : partout autour du tank, dans la zone gardée aussi, mais pas sur le cratère (les boules de feu)
  void jaillir(float dt, const pixelroad::Monde& monde, float x, float y, float vx, float vy, bool volcan = false);
  // Dans le cratère : prend peu à peu tout ce qui est à plus de rayon px de son centre, chaque case annoncée ANNONCE_MONTEE_S
  void monter(float dt, float rayon);
  void dansCratere(const Cratere* cratere) { cratere_ = cratere; }  // ses parois et ses rochers arrêtent la lave. Après remplir()
  // Jets annoncés, pas encore allumés : f(x, y, part) au milieu de chacun ; part : 0 à 1 de l'annonce
  template <class F>
  void jetsAnnonces(F f) const {
    for (const auto& jet : jets_)
      if (jet.actif && !jet.brule) f((jet.i + 0.5f) * TAILLE_LAVE, (jet.j + 0.5f) * TAILLE_LAVE, jet.age / ANNONCE_JET_S);
  }
  static int32_t caseDe(float v);         // case de lave contenant la coordonnée v
  Etat etat(int32_t i, int32_t j) const;  // RIEN hors de la fenêtre
  bool brule(float x, float y) const { return etat(caseDe(x), caseDe(y)) == BRULANTE; }
  int nbBrulantes() const;
  // Distance (px) de (x, y) au bord de la case la plus proche dans l'état e (0 : dessus), en cherchant
  // à rayon cases au plus ; -1 : aucune
  float distance(float x, float y, Etat e, int rayon) const;

  void poser(int32_t i, int32_t j, Etat e);  // tests
  // Le cratère (aventure_cratere.h) : sa lave, d'un coup ; la fenêtre le couvre en entier et ne bouge plus
  template <class EnLave>
  void remplir(float cx, float cy, int cases, EnLave enLave) {
    commencer(1, cx, cy);
    fixe_ = true;
    for (int j = 0; j < cases; j++)
      for (int i = 0; i < cases; i++)
        if (enLave(i, j)) poser(i, j, BRULANTE);
  }

 private:
  uint32_t hasard(uint32_t n);
  bool dedans(int32_t i, int32_t j) const { return i >= i0_ && j >= j0_ && i < i0_ + N && j < j0_ + N; }
  int place(int32_t i, int32_t j) const { return (int)(j & (N - 1)) * N + (int)(i & (N - 1)); }
  void deplacer(int32_t i0, int32_t j0);
  bool annoncer(const pixelroad::Monde& monde, int32_t i, int32_t j, int pas);
  void foyer(const pixelroad::Monde& monde, float x, float y, float vx, float vy);
  bool terreFerme(const pixelroad::Monde& monde, int32_t i, int32_t j);
  void poserMurs();
  bool dansZone(int32_t i, int32_t j) const;
  void refroidir();
  void vieillirJets(float dt);
  void pas(const pixelroad::Monde& monde, float difficulte);

  uint8_t cases_[N * N] = {};
  uint8_t delais_[N * N] = {};  // pas restants avant de brûler (ANNONCEE)
  int32_t i0_ = 0, j0_ = 0;     // coin de la fenêtre
  ModeLave mode_ = ModeLave::CALME;
  float sx_ = 0, sy_ = 0;       // le lieu gardé
  const Parcours* parcours_ = nullptr;
  bool pontLeve_ = false;
  bool fixe_ = false;           // remplir()
  const Cratere* cratere_ = nullptr;
  float reste_ = 0, avantFoyer_ = 0, eveil_ = 0;  // eveil_ : secondes depuis le réveil
  struct Jet {  // une croix de 5 cases
    int32_t i, j;
    float age;
    uint8_t siennes;  // un bit par case prise
    bool actif, brule;
  };
  static constexpr int MAX_JETS = 5;
  Jet jets_[MAX_JETS] = {};
  float avantJet_ = ENTRE_JETS_S;
  uint32_t etat_ = 1;
};

}  // namespace aventure
