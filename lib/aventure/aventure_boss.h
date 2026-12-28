#pragma once
// AVENTURE : le boss final (C++ pur, sans allocation, testé en native), une forteresse roulante de 92 x 82 px.
// Il sort du fond du cratère, puis quatre zones à détruire dans l'ordre (VIES_BOSS) : les deux chenilles, les deux canons
// latéraux, la tourelle, le cœur. Seule celle qui clignote est vulnérable ; le cœur s'ouvre et se referme. Les obus passent
// au-dessus de la coque et ricochent sur les zones pas encore vulnérables. Mine ou méga-obus : COUPS_EXPLOSION.
// Il roule vers le joueur (moins vite avec une seule chenille), passe sur la lave et écrase les rochers ; sans chenilles, il
// tourne sur place. Il s'arrête contre le tank, le blesse et le repousse (Partie).
// Ses attaques, selon la zone à détruire : chenilles, trois obus en éventail devant lui ; canons, un tir visé, l'un puis
// l'autre, annoncé par un trait rouge ; tourelle, une couronne d'obus, et des boules de feu (Lave::jaillir) ; cœur, la lave
// monte des bords (Lave::monter). C'est Partie qui lance les obus et mène la lave.
#include <cstdint>

#include "aventure_cratere.h"

namespace aventure {

enum class ZoneBoss : uint8_t { CHENILLES, CANONS, TOURELLE, COEUR, DETRUIT };
constexpr int NB_ZONES_BOSS = 4;
constexpr int VIES_BOSS[NB_ZONES_BOSS] = {5, 5, 10, 12};  // chacune des deux chenilles, chacun des deux canons
constexpr int COUPS_EXPLOSION = 3;
constexpr float BOSS_DEMI_L = 46, BOSS_DEMI_V = 41;       // px : sa coque, de côté et vers l'avant
constexpr float SORTIE_BOSS_S = 3, REPIT_BOSS_S = 1;      // il sort ; entre deux zones, rien n'est vulnérable
constexpr float COEUR_OUVERT_S = 4, COEUR_FERME_S = 3;
constexpr float CHUTE_BOSS_S = 2.5f;                      // il explose, puis disparaît
constexpr float VITESSE_BOSS = 20, VITESSE_BOSS_ABIME = 11, ROTATION_BOSS = 0.45f, ROTATION_BOSS_FIXE = 0.3f;  // px/s, rad/s
constexpr float ENTRE_EVENTAILS_S = 3.5f, ECART_EVENTAIL = 0.3f, VITESSE_EVENTAIL = 85;
constexpr float ENTRE_VISEES_S = 1.3f, VISEE_BOSS_S = 0.9f, VISEE_BOSS_FIGEE_S = 0.35f, VITESSE_VISEE = 130;  // puis le tir
constexpr float ENTRE_COURONNES_S = 3.2f, VITESSE_COURONNE = 70;
constexpr int OBUS_COURONNE = 8;
constexpr float PORTEE_BOSS = 125;                        // px : plus loin, ni éventail ni tir visé
constexpr float LAVE_BORD = 174, LAVE_FIN = 122, VITESSE_LAVE = 3;  // px du centre du cratère, px/s
constexpr float BOSS_LOIN = 75;                           // px du centre du cratère : on peut toujours passer entre lui et la paroi

enum EvenementBoss : uint8_t { BOSS_SORTI = 1, BOSS_ROCHER = 2, BOSS_ZONE = 4, BOSS_VAINCU = 8, BOSS_LAVE = 16 };  // la lave commence à monter
struct TirBoss {
  float x, y, angle, vitesse;
};
enum class Impact : uint8_t { RIEN, RICOCHET, TOUCHE };

class Boss {
 public:
  static constexpr int NB_PARTIES = 6;  // 0-1 chenilles, 2-3 canons, 4 tourelle, 5 cœur

  void commencer();  // au centre du cratère
  void actualiser(float dt, Cratere& cratere, float xJoueur, float yJoueur);
  bool actif() const { return actif_; }
  float x() const { return x_; }
  float y() const { return y_; }
  float angle() const { return angle_; }    // de son avant, comme un tank
  float echelle() const { return echelle_; }  // moins de 1 : il sort
  ZoneBoss zone() const { return zone_; }
  int vies(int partie) const { return vies_[partie]; }
  int viesZone(ZoneBoss z) const;
  bool coeurOuvert() const { return zone_ == ZoneBoss::COEUR && repit_ <= 0 && coeur_ < COEUR_OUVERT_S; }
  bool vulnerable(int partie) const;  // clignote
  bool blanchi(int partie) const { return touche_[partie] > 0; }
  uint8_t evenements() const { return evenements_; }
  int nbTirs() const { return nbTirs_; }  // partis pendant cette image
  const TirBoss& tir(int k) const { return tirs_[k]; }
  // Le trait de visée, de (x, y) sur portee px ; false : il ne vise pas
  bool visee(float& x, float& y, float& angle, float& portee, bool& figee) const;
  bool bouleDeFeu() const { return actif_ && zone_ == ZoneBoss::TOURELLE && repit_ <= 0; }
  float rayonLave() const { return rayonLave_; }  // la lave prend tout ce qui est plus loin du centre du cratère

  bool heurte(float x, float y) const;  // le tank du joueur en (x, y) le touche ; pas pendant qu'il sort
  bool contact(float x, float y, float r) const;  // un disque touche sa coque
  Impact toucher(float x, float y);               // obus du joueur en (x, y) : un coup si la zone est vulnérable
  // Explosion : COUPS_EXPLOSION à la partie vulnérable la plus proche, si elle est à moins de rayon px
  bool exploser(float x, float y, float rayon);

 private:
  void versLui(float x, float y, float& a, float& v) const;  // de côté, vers l'avant
  static float distance(int partie, float a, float v);
  void blesser(int partie, int coups);
  void attaquer(float dt, float xJoueur, float yJoueur);
  void tirer(float a, float v, float angle, float vitesse);
  void place(float a, float v, float& x, float& y) const;
  bool actif_ = false;
  float x_ = CENTRE_CRATERE, y_ = CENTRE_CRATERE, angle_ = 0, echelle_ = 1;
  ZoneBoss zone_ = ZoneBoss::CHENILLES;
  int vies_[NB_PARTIES] = {};
  float touche_[NB_PARTIES] = {};
  float repit_ = 0, coeur_ = 0, chute_ = 0;
  uint8_t evenements_ = 0;
  TirBoss tirs_[OBUS_COURONNE] = {};
  int nbTirs_ = 0;
  float avantTir_ = 0, visee_ = 0, angleVisee_ = 0, portee_ = 0;  // visee_ : s avant le tir, 0 : ne vise pas
  int canon_ = 0;                                                  // celui qui vise ; couronnes : leur décalage
  float rayonLave_ = LAVE_BORD;
  bool annoncee_ = false;  // la zone détruite
};

// Dessin : trois images préparées une fois (intact, épave, numéro de la partie)
constexpr int BOSS_IMAGE_L = 96, BOSS_IMAGE_H = 98;
struct ImagesBoss {
  uint16_t intact[BOSS_IMAGE_L * BOSS_IMAGE_H], epave[BOSS_IMAGE_L * BOSS_IMAGE_H];
  uint8_t partie[BOSS_IMAGE_L * BOSS_IMAGE_H];
};
void preparerBoss(ImagesBoss& images);
void dessinerBoss(uint16_t* image, int largeur, int hauteur, int32_t ox, int32_t oy, const Boss& boss, const ImagesBoss& images,
                  float temps);
void dessinerVisee(uint16_t* image, int largeur, int hauteur, int32_t ox, int32_t oy, const Boss& boss);
void dessinerBarreBoss(uint16_t* image, int largeur, int hauteur, int x, int y, const Boss& boss);  // 97 x 6 px

}  // namespace aventure
