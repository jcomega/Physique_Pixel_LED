#pragma once
// LAVE RUSH : armes et tanks ennemis (C++ pur, sans allocation, testé en native).
// Joueur : obus et mines comme dans Arène Combat, munitions qui reviennent peu à peu.
// Ennemis : 1 au début, jusqu'à MAX_ENNEMIS ; ils arrivent de l'extérieur de l'écran, surtout devant un
// joueur qui roule, lui coupent la route (semés, un autre arrive vite), gardent leurs distances et tirent quand ils sont à l'écran, tournés vers lui, sans obstacle
// entre eux ; ils posent parfois une mine. Ils évitent la lave et brûlent s'ils y sont pris. Un
// ennemi détruit (même par la lave) compte au score et laisse parfois un cœur.
// Caisses surprises : toutes pareilles, posées autour du joueur, parfois près de la lave (elle les
// brûle). On roule dessus pour découvrir le contenu : obus, mines, cœur ou recharge complète, au hasard
// mais surtout ce qui manque (2 vies ou moins : un cœur une fois sur deux). Un ennemi qui roule sur une
// caisse l'emporte (« ? » au-dessus de lui) et lâche une caisse dorée quand il est
// détruit : super bonus (munitions pleines, un cœur et une arme spéciale) ;
// certains (CHANCE_CHASSEUR, un seul à la fois) vont les chercher exprès.
// Armes spéciales : seulement dans les caisses, une à la fois, au prochain tir, sans coûter d'obus.
//   Mitraillette : COUPS_RAFALE coups d'affilée, tout seuls, dans la direction du tank.
//   Méga-obus : son explosion détruit tous les ennemis à RAYON_MEGA px (sans danger pour le joueur).
// Les mines ne touchent que l'autre camp ; se heurter ne fait rien perdre.
// Genres d'ennemis (comme AVENTURE) : un nouveau tous les ENTRE_GENRES_S à partir de PREMIER_GENRE_S, un seul de chaque
// à la fois. Éclaireur : rapide, tourne autour du joueur, tire peu. Kamikaze : fonce et explose, en blessant aussi les
// ennemis proches. Tireur : reste loin, un trait annonce son tir rapide. Blindé : lent, l'avant arrête les obus (pas les
// mines ni les méga-obus). Gros : trois obus en éventail, plus résistant.
// Les obus du joueur font tomber les maisons (deux tirs), ses mines et méga-obus aussi.
#include "armes.h"
#include "decor.h"

namespace laverush {

constexpr int OBUS_MAX = arenecombat::OBUS_PAR_MANCHE, MINES_MAX = arenecombat::MINES_PAR_MANCHE;
constexpr float RETOUR_OBUS_S = 3, RETOUR_MINE_S = 12;  // une munition de plus toutes les...
constexpr int VIES = 5;  // du joueur
constexpr int MAX_ENNEMIS = 4;
constexpr int VIES_ENNEMI = 2;
constexpr uint32_t CHANCE_CHASSEUR = 40;  // % des ennemis
// Dans l'ordre d'arrivée
enum class Genre : uint8_t { TANK, ECLAIREUR, KAMIKAZE, TIREUR, BLINDE, GROS };
constexpr int NB_GENRES = 6;
const char* nomGenre(Genre g);  // sans accent, pour l'écran
constexpr float PREMIER_GENRE_S = 45, ENTRE_GENRES_S = 30;  // avant : LAVE RUSH comme d'habitude
int niveauDe(float duree);                                  // genres permis après duree s : 0 à NB_GENRES - 1
constexpr uint32_t CHANCE_GENRE = 60;                       // % des arrivées, dès qu'un genre est possible
constexpr int COUPS_CHAMP = 2;               // un blindé sur deux a un champ de force ; mine, méga ou explosion : éclate
constexpr float RAYON_CHAMP = 12, CHAMP_EN_PLUS = 5;  // px : dessin ; plus gros à toucher
constexpr float RAYON_BLINDE_EN_PLUS = 2, RAYON_GROS_EN_PLUS = 3;
constexpr int VIES_GROS = 4;                 // mine ou méga-obus : 3
constexpr float VITESSE_GROS = 0.7f, ECART_TIRS_GROS = 0.3f;
constexpr float RAYON_KAMIKAZE = 16;         // px : son explosion
constexpr float VISEE_S = 1.1f, VISEE_FIGEE_S = 0.4f;  // tireur : durée du trait, dont la fin sans suivre le joueur
constexpr float VITESSE_OBUS_TIREUR = 170;             // px/s
constexpr float PREMIER_ENNEMI_S = 12, ENNEMI_DE_PLUS_S = 48;  // un ennemi de plus à la fois toutes les 48 s
constexpr float VITESSE_OBUS_ENNEMI = 85;  // px/s : on peut l'éviter
constexpr float DUREE_COEUR_S = 12;
constexpr int MAX_CAISSES = 3;                            // posées à la fois...
constexpr int PLACES_CAISSES = MAX_CAISSES + MAX_ENNEMIS;  // ... plus celles que lâchent les voleurs
constexpr float PREMIERE_CAISSE_S = 5, ENTRE_CAISSES_S = 4, DUREE_CAISSE_S = 25;  // pas de nouvelle caisse quand rien ne manque
constexpr int CAISSE_OBUS = 3, CAISSE_MINES = 2, CAISSE_POINTS = 5;  // points : seulement si tout est déjà plein
enum class Contenu : uint8_t { OBUS, MINES, COEUR, RECHARGE, POINTS, MEGA, RAFALE, SUPER };
constexpr uint32_t CHANCE_MEGA = 10, CHANCE_RAFALE = 10;  // % des caisses
constexpr int COUPS_RAFALE = 14;
constexpr float PERIODE_RAFALE_S = 0.1f;
constexpr float RAYON_MEGA = 18;       // px
// Traces noires laissées au sol et sur le décor par les explosions (rayon en px, comme Arène Combat)
constexpr int TRACE_OBUS = arenecombat::RAYON_TRACE_OBUS, TRACE_MINE = arenecombat::RAYON_TRACE_MINE, TRACE_DETRUIT = 7;

// Ce qui s'est passé pendant le dernier actualiser()
enum EvenementCombat : uint16_t {
  EVT_TIR_ENNEMI = 1, EVT_IMPACT = 2, EVT_TOUCHE = 4, EVT_DETRUIT = 8, EVT_MINE = 16, EVT_COUP = 32, EVT_COEUR = 64,
  EVT_CAISSE = 128, EVT_MEGA = 256, EVT_RAFALE = 512,  // un coup de mitraillette
  EVT_RICOCHET = 1024                                  // obus arrêté par l'avant d'un blindé
};

// Forcer un arbre freine un tank, joueur ou ennemi (comme AVENTURE)
constexpr float RALENTI_ARBRE_S = 0.6f, ARBRE_RALENTIT = 0.3f;  // durée, part de la vitesse gardée

struct Ennemi {
  pixelroad::Voiture tank;
  bool actif = false;
  int8_t vies = 0;
  float vitesse = 0, cap = 0;  // cap : direction voulue
  bool vise = false;           // s'arrête et se tourne vers le joueur
  float recharge = 0, mine = 0, brulure = 0, touche = 0;  // touche : clignote après un coup
  float distance = 0;          // chenilles
  float ralenti = 0;           // s : un arbre vient de tomber sous lui
  bool voleur = false;         // porte une caisse
  bool chasseur = false;       // va chercher les caisses (sans tirer) jusqu'à en avoir une
  Genre genre = Genre::TANK;
  int8_t champ = 0;            // blindé : obus que son champ de force arrête encore
  bool horaire = false;        // éclaireur : son sens autour du joueur
  float visee = 0, portee = 0;  // tireur : s avant son tir (0 : ne vise pas), longueur du trait
};

class Combat {
 public:
  void commencer(uint32_t graine);

  bool tirer(const pixelroad::Voiture& joueur);  // false : plus de munitions ou trop tôt
  bool poser(const pixelroad::Voiture& joueur, Decor& decor, const Lave& lave);
  // intouchable : le joueur vient d'être touché. Résultat dans evenements()
  void actualiser(float dt, const pixelroad::Monde& monde, Decor& decor, const Lave& lave,
                  const pixelroad::Voiture& joueur, int vies, float duree, bool intouchable);
  // Un ennemi empêche-t-il le joueur d'aller de (x, y) en (nx, ny) ? (seulement en s'en approchant)
  bool gene(float x, float y, float nx, float ny) const;

  bool degage(float x, float y) const;  // ni ennemi ni mine ennemie tout près (dépannage)

  uint16_t evenements() const { return evenements_; }
  int obus() const { return obus_; }
  int mines() const { return mines_; }
  bool mega() const { return mega_; }
  bool rafale() const { return rafale_; }          // mitraillette prête...
  bool enRafale() const { return coupsRafale_ > 0; }  // ... ou en train de tirer
  int detruits() const { return detruits_; }
  int points() const { return points_; }  // gagnés dans les caisses
  Contenu contenu() const { return contenu_; }  // de la dernière caisse (EVT_CAISSE)
  int nbCaisses() const;
  bool caisse(int k, float& x, float& y) const;  // false : pas de caisse k
  const Ennemi& ennemi(int k) const { return ennemis_[k]; }
  int nbEnnemis() const;
  int vols() const { return vols_; }  // caisses prises par des ennemis
  int minesEnnemies() const { return minesEnnemies_; }  // posées depuis le début du tour

  // Coin de l'image au point (ox, oy) du monde ; ms : clignotements
  void dessinerSol(uint16_t* image, int largeur, int hauteur, int32_t ox, int32_t oy) const;  // mines, cœurs, ennemis
  void dessinerTirs(uint16_t* image, int largeur, int hauteur, int32_t ox, int32_t oy) const;
  // Traces des nouvelles explosions (une seule fois chacune) : noircir(x, y, rayon), par ex. Tuiles::noircir
  template <class Noircir>
  void traces(Noircir noircir) {
    for (auto& e : explosions_)
      if (e.active && e.trace) {
        noircir(e.x, e.y, (int)e.trace);
        e.trace = 0;
      }
  }

  void ajouterEnnemi(float x, float y, float angle, Genre genre = Genre::TANK);  // tests
  Ennemi& ennemiModifiable(int k) { return ennemis_[k]; }
  void freiner(int k);  // l'ennemi k vient d'écraser un arbre
  void poserCoeur(float x, float y);
  void poserCaisse(float x, float y, bool doree = false);
  void ouvrir(Contenu c, int vies);  // donne le contenu (adapté s'il ne sert à rien), vies du joueur

 private:
  struct Obus {
    float x, y, vx, vy, age;
    bool ennemi, actif, mega;
  };
  struct Mine {
    float x, y, age;
    bool ennemi, active;
  };
  struct Explosion {
    float x, y, age;
    bool active;
    uint8_t trace;  // rayon de la trace à laisser au sol (0 : déjà faite)
    bool etincelle;  // ricochet
  };
  struct Objet {
    float x, y, age;
    bool actif, doree;
  };
  uint32_t hasard(uint32_t n);
  bool lancer(const pixelroad::Voiture& tank, float vitesse, bool ennemi, bool mega = false);
  void exploser(float x, float y, int rayonTrace);
  void exploserMega(float x, float y, int joueurVies);
  void blesser(Ennemi& e, int joueurVies);
  void frapper(Ennemi& e, int joueurVies);  // mine, méga-obus, explosion
  void souffler(float x, float y, int joueurVies);
  void ricocher(float x, float y);
  void apparaitre(const pixelroad::Monde& monde, Decor& decor, const Lave& lave, const pixelroad::Voiture& j);
  Contenu tirerContenu(int vies);
  bool caisseProche(const Ennemi& e, float& x, float& y) const;  // la plus proche, à PORTEE_CHASSEUR px
  void placerCaisse(Decor& decor, const Lave& lave, const pixelroad::Voiture& j);
  void decider(Ennemi& e, const pixelroad::Monde& monde, const Decor& decor, const Lave& lave, const pixelroad::Voiture& j);
  void conduire(Ennemi& e, float dt, const pixelroad::Monde& monde, Decor& decor, const Lave& lave,
                const pixelroad::Voiture& j, float difficulte);

  static constexpr int MAX_OBUS = 28, MAX_MINES = MINES_MAX + 3, MAX_EXPLOSIONS = 14, MAX_COEURS = 3;
  Ennemi ennemis_[MAX_ENNEMIS];
  Obus tirs_[MAX_OBUS] = {};
  Mine posees_[MAX_MINES] = {};
  Explosion explosions_[MAX_EXPLOSIONS] = {};
  Objet coeurs_[MAX_COEURS] = {}, caisses_[PLACES_CAISSES] = {};
  float avantCaisse_ = PREMIERE_CAISSE_S;
  int points_ = 0;
  bool mega_ = false, rafale_ = false;
  int coupsRafale_ = 0;
  float avantCoup_ = 0;
  Contenu contenu_ = Contenu::OBUS;
  int obus_ = OBUS_MAX, mines_ = MINES_MAX, detruits_ = 0, minesEnnemies_ = 0, vols_ = 0;
  float recharge_ = 0, rechargeMine_ = 0, retourObus_ = 0, retourMine_ = 0;
  float avantEnnemi_ = 0;
  int tourDeDecider_ = 0;  // un ennemi réfléchit par image
  int niveau_ = 0;         // genres permis
  float xJoueur_ = 0, yJoueur_ = 0;
  bool souffle_ = false;   // le joueur est pris dans l'explosion d'un kamikaze
  uint16_t evenements_ = 0;
  uint32_t etat_ = 1;
};

}  // namespace laverush
