#pragma once
// Arène Combat : canon et mines (C++ pur, sans allocation, testé en native).
// Obus : tout droit devant la voiture, arrêté par les murs, la barrière et les objets, passe
// au-dessus de l'eau. Mine : posée derrière la voiture, active après ARMEMENT_MINE_S, pour les deux
// joueurs. Munitions par manche ; obus et mines disparaissent au changement d'arène.
#include <cstdint>

#include "duel.h"

namespace arenecombat {

constexpr int OBUS_PAR_MANCHE = 5, MINES_PAR_MANCHE = 3;
constexpr float VITESSE_OBUS = 155;       // px/s (voiture : 62 sur une route)
constexpr float RECHARGE_CANON_S = 0.5f;  // entre deux obus du même joueur
constexpr float RECHARGE_MINE_S = 0.5f;   // entre deux mines du même joueur
constexpr float ARMEMENT_MINE_S = 1;
constexpr float DUREE_EXPLOSION_S = 0.35f;
constexpr int RAYON_TRACE_OBUS = 5, RAYON_TRACE_MINE = 10;  // px : zone noircie par l'explosion

// Ce qui s'est passé pendant le dernier actualiser() (sons)
constexpr uint8_t EVT_IMPACT = 1;  // obus contre le décor
constexpr uint8_t EVT_OBUS = 2;    // obus sur une voiture
constexpr uint8_t EVT_MINE = 4;    // mine qui explose
constexpr uint8_t EVT_PARE = 8;    // obus sur une voiture intouchable

// Le point (x, y) est-il sur la voiture, agrandie de marge ?
bool surVoiture(const Voiture& v, float x, float y, float marge);

class Armes {
 public:
  void nouvelleManche();  // munitions pleines, plus rien dans l'arène
  void recharger();       // munitions pleines
  void ajouter(int k, int obus, int mines);  // bonus : au plus les munitions d'un début de manche
  bool aSec() const;                         // plus personne n'a de munitions
  void vider();           // changement d'arène : munitions gardées

  // La voiture k tire ou pose une mine ; false : plus de munitions, trop tôt après la précédente, pas de place
  bool tirer(int k, const Duel& duel);
  bool poser(int k, const Duel& duel);
  // Avance de dt secondes. intouchables : bit k = la voiture k ne craint rien (l'obus s'arrête
  // dessus, la mine attend). Retourne les voitures touchées (bit k)
  uint8_t actualiser(float dt, const Duel& duel, uint8_t intouchables);

  // Endroits des mines posées (MAX_MINES au plus) : nombre écrit
  int minesPosees(Place* sortie) const;
  static constexpr int MAX_MINES = 2 * MINES_PAR_MANCHE;

  int obus(int k) const { return obus_[k]; }
  int mines(int k) const { return mines_[k]; }
  // Voiture détruite en (x, y) : plusieurs explosions qui se suivent. Puis, la manche finie, animer()
  // fait avancer les explosions seules (obus et mines figés)
  void detruire(float x, float y);
  void animer(float dt);

  uint8_t evenements() const { return evenements_; }

  // Noircit le fond peint de l'arène (COTE_ARENE x COTE_ARENE, RGB565) autour des explosions qui
  // n'y ont pas encore laissé de trace (sol, mur et décor, pas l'eau). Après chaque actualiser()
  void noircirFond(const Arene& a, uint16_t* fond);

  // Mines, obus et explosions dans une image (largeur x hauteur) dont le coin haut gauche est au
  // point (ox, oy) du monde
  void dessinerMines(uint16_t* image, int largeur, int hauteur, int32_t ox, int32_t oy) const;  // sous les voitures
  void dessinerTirs(uint16_t* image, int largeur, int hauteur, int32_t ox, int32_t oy) const;   // dessus
  // Munitions des deux joueurs sous dessinerScore() : obus en jaune, mines en rouge
  void dessinerMunitions(uint16_t* image, int largeur, int hauteur) const;

 private:
  struct Obus {
    float x, y, vx, vy;
    int tireur;
    bool actif;
  };
  struct Mine {
    float x, y, age;
    bool active;  // posée
  };
  struct Explosion {
    float x, y, age;  // age < 0 : pas encore commencée
    bool active;
    uint8_t trace;  // rayon de la trace à laisser (0 : déjà faite)
  };
  void exploser(float x, float y, int rayonTrace, float retard = 0);

  static constexpr int MAX_OBUS = 2 * OBUS_PAR_MANCHE, MAX_EXPLOSIONS = 8;
  Obus tirs_[MAX_OBUS] = {};
  Mine posees_[MAX_MINES] = {};
  Explosion explosions_[MAX_EXPLOSIONS] = {};
  int obus_[2] = {}, mines_[2] = {};
  float recharge_[2] = {}, rechargeMine_[2] = {};
  uint8_t evenements_ = 0;
};

}  // namespace arenecombat
