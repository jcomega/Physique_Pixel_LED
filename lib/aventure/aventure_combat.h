#pragma once
// AVENTURE : armes et tanks ennemis (C++ pur, sans allocation, testé en native).
// Joueur : obus et mines comme dans Arène Combat, munitions qui reviennent peu à peu.
// Ennemis : autant que la partie en demande, jusqu'à MAX_ENNEMIS ; ils arrivent de l'extérieur de l'écran, surtout devant un
// joueur qui roule, lui coupent la route (semés, un autre arrive plus tard), gardent leurs distances et tirent quand ils sont à l'écran, tournés vers lui, sans obstacle
// entre eux ; ils posent parfois une mine. Ils évitent la lave et brûlent s'ils y sont pris. Un
// ennemi détruit (même par la lave) compte au score et laisse parfois un cœur.
// Gardiens : sur le parcours du cristal, couleur acier. Ils font leur ronde, attaquent un joueur à VUE_GARDIEN px
// sans s'éloigner de plus de LAISSE px de leur ronde, y retournent quand il part, et le poursuivent quand le cristal est
// pris. Un gardien ne vole pas de caisse et ne disparaît pas quand le joueur s'éloigne.
// Sentinelle : le tank d'un poste de contrôle (aventure_postes.h), couleur acier. Il ne bouge pas, se tourne vers le
// joueur et tire ; libéré (sa barrière est détruite), il le poursuit comme les autres.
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
#include "aventure_butin.h"
#include "armes.h"
#include "aventure_decor.h"
#include "aventure_parcours.h"
#include "police.h"

namespace aventure {

constexpr int OBUS_MAX = arenecombat::OBUS_PAR_MANCHE, MINES_MAX = arenecombat::MINES_PAR_MANCHE;
constexpr float RETOUR_OBUS_S = 3, RETOUR_MINE_S = 12;  // une munition de plus toutes les...
constexpr int VIES = 5;  // du joueur
constexpr int OBUS_MAX_AMELIORE = OBUS_MAX + 2, MINES_MAX_AMELIORE = MINES_MAX + 2;
struct Limites {  // du joueur ; augmentées par les cristaux gagnés (aventure_quete.h)
  int vies = VIES, obus = OBUS_MAX, mines = MINES_MAX;
  float retourObus = RETOUR_OBUS_S;
};
constexpr int MAX_ENNEMIS = 12;  // gardiens (MAX_GARDIENS au plus), sentinelle et ennemis qui arrivent
constexpr int VIES_ENNEMI = 2;
// Tours d'une forteresse : elles tirent dès que le joueur est à l'écran, par-dessus les douves. Un méga-obus en détruit une
constexpr int VIES_TOUR = 3;
constexpr float DEMI_TOUR_PX = 12, PORTEE_TOUR = 72;  // px : demi-côté, distance au joueur
constexpr float RECHARGE_TOUR_S = 3;                  // plus 0 à 0,8 s au hasard
constexpr int VIES_CHEF = 8;            // le gros tank qui garde le cratère : une mine ou un méga-obus en enlève 3
constexpr int VIES_GROS = 4;            // le même, sur les routes : mine ou méga-obus, 3 aussi
constexpr float RAYON_CHEF_EN_PLUS = 3;  // px : plus gros à toucher
constexpr float ECART_TIRS_CHEF = 0.3f;  // rad : il tire trois obus en éventail
constexpr float VITESSE_CHEF = 0.7f;     // part de celle des autres
// Ennemis variés, dans tous les biomes : un genre de plus à chaque cristal gagné, un seul de chaque à la fois
//   Éclaireur : rapide, tourne autour du joueur, tire peu. Blindé : lent, l'avant arrête les obus (pas les mines ni les
//   méga-obus). Kamikaze : fonce sur le joueur et explose, en blessant aussi les ennemis proches. Tireur : reste loin,
//   un trait annonce son tir rapide. Gros : comme le chef du volcan (trois obus en éventail), moins résistant.
enum class Genre : uint8_t { TANK, ECLAIREUR, BLINDE, KAMIKAZE, TIREUR, GROS };
constexpr int NB_GENRES = 6;
const char* nomGenre(Genre g);            // sans accent, pour l'écran
constexpr uint32_t CHANCE_GENRE = 60;     // % des arrivées, dès qu'un genre est possible
// Un blindé sur deux a un champ de force : une bulle qui absorbe des obus de tous les côtés avant d'éclater
constexpr int COUPS_CHAMP = 2;               // obus ; mine, méga-obus ou explosion : éclate d'un coup
constexpr float RAYON_CHAMP = 12, CHAMP_EN_PLUS = 5;  // px : dessin ; plus gros à toucher
constexpr float RAYON_BLINDE_EN_PLUS = 2;  // px : plus gros à toucher
constexpr float RAYON_KAMIKAZE = 16;      // px : son explosion
constexpr float VISEE_S = 1.1f, VISEE_FIGEE_S = 0.4f;  // tireur : durée du trait, dont la fin sans suivre le joueur
constexpr float VITESSE_OBUS_TIREUR = 170;             // px/s
constexpr uint32_t CHANCE_CHASSEUR = 40;  // % des ennemis
constexpr int TANKS_EMBUSCADE = 3, VIES_EMBUSCADE = 1;  // arrivent ensemble, détruits d'un seul obus
constexpr int MINES_PONTS = 4;  // posées près des ponts (miner()), en même temps
constexpr float ENTRE_ENNEMIS_S = 8;  // répit après une arrivée ou un ennemi semé (exploration : plus long que LAVE RUSH)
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
  EVT_CHEF = 1024,   // le gros tank chef est détruit
  EVT_TOUR = 2048,   // une tour est détruite
  EVT_RICOCHET = 4096  // obus arrêté par l'avant d'un blindé
};

// Forcer un arbre freine un tank, joueur ou ennemi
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
  bool gardien = false;        // fait sa ronde autour du cristal
  bool alerte = false;         // gardien qui a repéré le joueur
  bool sentinelle = false, fixe = false;  // d'un poste ; fixe : à son poste
  bool chef = false;           // le gros tank du volcan (un gardien)
  Genre genre = Genre::TANK;
  int8_t champ = 0;            // blindé : obus que son champ de force arrête encore
  bool horaire = false;        // éclaireur : son sens autour du joueur
  float visee = 0, portee = 0;  // tireur : s avant son tir (0 : ne vise pas), longueur du trait
  uint8_t numero = 0;          // du gardien, dans son parcours
  uint8_t versRonde = 0;       // prochain bout de sa ronde
  float rx[2] = {}, ry[2] = {};
};

class Combat {
 public:
  void commencer(uint32_t graine);
  // Zone de paix (la base) : les ennemis n'y arrivent pas et n'y entrent pas. Après commencer()
  void paix(float x, float y, float rayon) {
    xPaix_ = x;
    yPaix_ = y;
    rPaix_ = rayon;
  }
  // Zone du cristal, interdite aux ennemis qui ne sont pas gardiens (rayon 0 : aucune). poursuite : le cristal est
  // pris, les gardiens quittent leur poste
  void zone(float x, float y, float rayon) {
    xZone_ = x;
    yZone_ = y;
    rZone_ = rayon;
  }
  void poursuite(bool active) { poursuite_ = active; }
  void proteger(int k) { ennemis_[k].champ = COUPS_CHAMP; }  // champ de force (tests)
  // Et sa ronde, de (x0, y0) à (x1, y1)
  void ajouterGardien(int numero, float x0, float y0, float x1, float y1, Genre genre = Genre::TANK);
  void ajouterChef(float x0, float y0, float x1, float y1);  // et sa ronde ; compte comme un gardien
  uint8_t retirerGardiens();  // un bit par gardien encore là
  void ajouterTour(int numero, float x, float y);
  uint8_t retirerTours();  // un bit par tour encore debout
  int nbTours() const;
  bool ajouterSentinelle(float x, float y, float angle);  // false : plus de place
  void retirerSentinelle();        // celle qui est à son poste
  void libererSentinelle();        // elle peut bouger
  bool sentinelle() const;         // une est à son poste
  int coupsBarriere() const { return coupsBarriere_; }  // obus du joueur, pendant le dernier actualiser()
  void eclater(float x, float y) { exploser(x, y, TRACE_MINE); }
  void limites(const Limites& l) {  // munitions pleines. Après commencer()
    limites_ = l;
    recharger();
  }
  const Limites& limites() const { return limites_; }
  bool chefVivant() const;
  void varier(int niveau) { niveau_ = niveau < NB_GENRES ? niveau : NB_GENRES - 1; }  // genres possibles (0 : aucun)
  int nbGardiens() const;
  int nbArrives() const { return nbEnnemis() - nbGardiens() - sentinelle(); }  // ni gardiens ni sentinelle à son poste
  bool manque() const { return obus_ < limites_.obus || mines_ < limites_.mines; }
  void recharger() {
    obus_ = limites_.obus;
    mines_ = limites_.mines;
  }

  bool tirer(const pixelroad::Voiture& joueur);  // false : plus de munitions ou trop tôt
  bool poser(const pixelroad::Voiture& joueur, Decor& decor, const Lave& lave);
  // voulus : ennemis présents à la fois, sans compter les gardiens ; difficulte : 0 à 1 (vitesse et tirs des ennemis) ;
  // intouchable : le joueur vient d'être touché. Résultat dans evenements()
  void actualiser(float dt, const pixelroad::Monde& monde, Decor& decor, const Lave& lave,
                  const pixelroad::Voiture& joueur, int vies, int voulus, float difficulte, bool intouchable);
  // Un ennemi empêche-t-il le joueur d'aller de (x, y) en (nx, ny) ? (seulement en s'en approchant)
  bool gene(float x, float y, float nx, float ny) const;

  // TANKS_EMBUSCADE tanks arrivent d'un coup (moins s'ils n'ont pas de place en 1 s)
  void embuscade() {
    embuscade_ = TANKS_EMBUSCADE;
    finEmbuscade_ = 1;
  }
  void freiner(int k);  // l'ennemi k vient d'écraser un arbre
  bool miner(float x, float y);  // une mine ennemie là ; false : MINES_PONTS mines ennemies ou plus déjà posées
  // Patrouilles que les obus et les mines du joueur détruisent (nullptr : aucune). Après commencer()
  void surveiller(pixelroad::Police* police) { police_ = police; }
  void affronter(Boss* boss) { boss_ = boss; }  // le boss du cratère (nullptr : aucun). Après commencer()
  void tirerBoss(float x, float y, float angle, float vitesse);
  void recolter(Butin* butin) { butin_ = butin; }  // chaque tank détruit y laisse une pièce

  bool degage(float x, float y) const;  // ni ennemi ni mine ennemie tout près (dépannage)

  uint16_t evenements() const { return evenements_; }
  int obus() const { return obus_; }
  int mines() const { return mines_; }
  template <class F>
  void tirsJoueur(F tir) const {  // tir(x, y) : les obus du joueur en vol
    for (const auto& o : tirs_)
      if (o.actif && !o.ennemi) tir(o.x, o.y);
  }
  int tirsEnnemis() const {  // obus ennemis en vol
    int n = 0;
    for (const auto& o : tirs_) n += o.actif && o.ennemi;
    return n;
  }
  bool mega() const { return mega_; }
  bool donnerMega() {  // false : une arme spéciale est déjà prête
    if (mega_ || rafale_) return false;
    return mega_ = true;
  }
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
  struct Tour {
    float x, y, recharge, touche, angle;
    int8_t vies;  // 0 : détruite, encore dessinée
    bool active;
  };
  void actualiserTours(float dt, const Decor& decor, const Lave& lave, const pixelroad::Voiture& j);
  bool toucherTour(float x, float y, bool mega);
  uint32_t hasard(uint32_t n);
  bool lancer(const pixelroad::Voiture& tank, float vitesse, bool ennemi, bool mega = false);
  void exploser(float x, float y, int rayonTrace);
  void ricocher(float x, float y);
  void souffler(float x, float y, int joueurVies);  // explosion d'un kamikaze
  void exploserMega(float x, float y, int joueurVies);
  void blesser(Ennemi& e, int joueurVies);
  void frapper(Ennemi& e, int joueurVies);  // mine ou explosion
  int apparaitre(const pixelroad::Monde& monde, Decor& decor, const Lave& lave, const pixelroad::Voiture& j);
  Contenu tirerContenu(int vies);
  bool caisseProche(const Ennemi& e, float& x, float& y) const;  // la plus proche, à PORTEE_CHASSEUR px
  void placerCaisse(Decor& decor, const Lave& lave, const pixelroad::Voiture& j);
  void decider(Ennemi& e, const pixelroad::Monde& monde, const Decor& decor, const Lave& lave, const pixelroad::Voiture& j);
  void conduire(Ennemi& e, float dt, const pixelroad::Monde& monde, Decor& decor, const Lave& lave,
                const pixelroad::Voiture& j, float difficulte);

  static constexpr int MAX_OBUS = 28, MAX_MINES = MINES_MAX_AMELIORE + 3 + MINES_PONTS, MAX_EXPLOSIONS = 14, MAX_COEURS = 3;
  Limites limites_;
  Ennemi ennemis_[MAX_ENNEMIS];
  Tour tours_[MAX_TOURS] = {};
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
  float avantEnnemi_ = 0, finEmbuscade_ = 0;
  int niveau_ = 0;                       // varier()
  float xJoueur_ = 0, yJoueur_ = 0;
  bool souffle_ = false;                 // un kamikaze a explosé tout près du joueur
  int embuscade_ = 0;  // tanks encore attendus
  float xPaix_ = 0, yPaix_ = 0, rPaix_ = 0;
  float xZone_ = 0, yZone_ = 0, rZone_ = 0;
  bool poursuite_ = false;
  bool interdit(const Ennemi& e, float x, float y) const;
  bool enPaix(float x, float y) const;
  int coupsBarriere_ = 0;
  Butin* butin_ = nullptr;
  Boss* boss_ = nullptr;
  pixelroad::Police* police_ = nullptr;
  bool toucherPolice(float x, float y, float rayon);  // détruit celles à rayon px
  int tourDeDecider_ = 0;  // un ennemi réfléchit par image
  uint16_t evenements_ = 0;
  uint32_t etat_ = 1;
};

}  // namespace aventure
