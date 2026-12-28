#pragma once
// AVENTURE : l'exploration en tank (C++ pur, sans allocation, testé en native).
//   ATTENTE : tank devant sa base (aventure_base.h) ; rien ne bouge avant la première commande.
//   COURSE  : aller chercher le cristal, au bout d'un parcours entre des murs de lave (aventure_parcours.h),
//             avec ses gardiens (combat.h). Le prendre réveille la lave (aventure_lave.h) et les gardiens : fuir sa
//             zone (RAYON_ZONE), puis ramener le cristal à la base, où il est gagné. La lave
//             reste réveillée dans la zone jusque-là : y retourner est dangereux. Près de la base : pas d'ennemi,
//             tank intouchable, vies et munitions rechargées au point de dépôt.
//             Dans la lave : un point de vie tout de suite, puis un
//             de temps en temps, et le tank avance moins vite. Plus de vie = fini.
//             Armes, ennemis, cœurs à ramasser : combat.h ; un obus ou une mine ennemis = une vie,
//             puis intouchable INTOUCHABLE_S (pas contre la lave).
//   FINI    : plus de vie ; repartir() ramène à la base, vies pleines. Un cristal porté est tombé là où le tank a été
//             détruit (à aller rechercher) ; dans la zone de lave, il est revenu à sa place.
//   GAGNEE  : cristal déposé à la base : le tank est amélioré (aventure_quete.h). continuer() repart chercher les autres.
// Un seul lieu est actif à la fois (murs, lave et gardiens) : celui du cristal manquant le plus proche du tank. Les lieux
// sont trop éloignés pour en voir deux ensemble. On ne porte qu'un cristal ; en prendre un autre quand le premier est
// tombé renvoie celui-ci à sa place. Gardiens détruits : partis jusqu'à la prochaine défaite.
// Le tank pivote sur place et sa collision est un disque : tourner ne le bloque jamais. Il glisse le
// long de l'eau et du décor. Hors route, il ralentit peu. Un objet pris par la lave a brûlé : on passe.
// Les tanks (joueur et ennemis) roulent sur les cactus et les buissons et les écrasent : un obus passe alors dessus.
#include "aventure_base.h"
#include "aventure_boss.h"
#include "aventure_combat.h"
#include "aventure_decor.h"
#include "aventure_lave.h"
#include "aventure_lieux.h"
#include "aventure_boutique.h"
#include "aventure_butin.h"
#include "aventure_magasins.h"
#include "aventure_postes.h"
#include "aventure_quete.h"
#include "police.h"
#include "voiture.h"

namespace aventure {

constexpr float INTOUCHABLE_S = 2.5f;
constexpr float PREMIER_BOUCLIER_S = 10, ENTRE_BOUCLIERS_S = 20;  // coffres au bouclier du boss ; après l'avoir ramassé
constexpr float RECUL_BOSS_S = 0.2f, VITESSE_RECUL = 110;  // px/s : repoussé quand le boss le touche
constexpr float DISTANCE_VOLCAN = 800;  // px de la base au moins
// Le cristal pris : des tanks sortent des bâtiments de la forteresse, l'un après l'autre
constexpr float PREMIER_RENFORT_S = 1, ENTRE_RENFORTS_S = 1.5f;
constexpr float RONDE_CHEF = 14, DEVANT_CHEF = 22;  // px : de chaque côté de la grotte, devant elle
constexpr float PREMIER_ENNEMI_S = 12;        // tranquille après chaque départ de la base
constexpr float RAYON_GARDE = 125;            // px autour du cristal : seulement ses gardiens
constexpr float TOUCHE_CRISTAL = 5;           // px, en plus du rayon du tank
constexpr float ROTATION_TANK = 2.8f;      // rad/s
constexpr float ACCELERATION_TANK = 110;   // px/s²
constexpr float RECUL_TANK = 0.6f;         // vitesse en marche arrière
constexpr float LAVE_RALENTIT = 0.6f;
// Dangers des régions, hors de la zone du lieu actif (son parcours suffit). Neige : le tank glisse, sa vitesse ne suit
// son avant que peu à peu (par seconde : plus c'est petit, plus il glisse ; moins sur les routes). Désert : la lave
// jaillit (Lave::jaillir). Forêt : trois tanks arrivent ensemble. Ville : la police de Pixel
// Road (police.h) arrive par les rues ; la toucher coûte une vie, puis elle s'en va ; un obus ou une mine la détruit
// Lacs : des mines aux entrées des ponts, sur un côté de la route (il reste la place de passer de l'autre)
constexpr float MINE_AVANT_PONT = 10, MINE_COTE = 7;       // px : de l'entrée du pont, du milieu de la route
constexpr float MINE_PONT_MIN = 72, MINE_PONT_MAX = 125;  // px : distance au tank, hors de l'écran
constexpr float PREMIERE_EMBUSCADE_S = 5, ENTRE_EMBUSCADES_S = 30;  // de forêt ; pas avec d'autres ennemis autour
constexpr float POLICE_ARRIVE_S = 5;  // en ville depuis ce temps : 1re patrouille ; la 2e 25 s plus tard
constexpr float ADHERENCE_NEIGE = 4, ADHERENCE_VERGLAS = 8;
// Dépannage (tank coincé) : remis ailleurs, sur une route proche
constexpr float DEPANNAGE_APRES_CONTACT_S = 3, DEPANNAGE_PRES_DU_CHOC = 12;  // accepté comme dans Pixel Road
constexpr float DELAI_DEPANNAGE_S = 3;                      // entre deux
constexpr float DEPANNAGE_MIN = 24, DEPANNAGE_MAX = 112;    // px : distance du nouvel endroit...
constexpr float DEPANNAGE_LOIN = 200;                       // ... ou jusque-là si la lave est partout
constexpr float DEPANNAGE_REPETE_S = 10;  // redemandé avant ce délai : plus loin...
constexpr float ECART_DEPANNAGES = 32;    // ... du point précédent, d'autant de px à chaque fois...
constexpr float ECART_DEPANNAGES_MAX = 64;  // ... au plus
constexpr int MARGE_LAVE_DEPANNAGE = 2;                     // cases sans lave autour

float vitesseTank(pixelroad::Sol sol);  // px/s au plus

enum class Etat : uint8_t { ATTENTE, COURSE, FINI, GAGNEE };
enum class EtatCristal : uint8_t { EN_PLACE, PORTE, TOMBE, DEPOSE };
enum Evenement : uint16_t {
  EVT_DEPART = 1, EVT_BRULE = 2, EVT_FIN = 4, EVT_CRISTAL_PRIS = 8,  // aussi : ramassé après être tombé
  EVT_CRISTAL_GAGNE = 16, EVT_SORTI = 32,                            // sorti de la zone de lave avec le cristal
  EVT_RECHARGE = 64,                                                 // vies et munitions, à la base
  EVT_POSTE = 128,                                                   // un poste de contrôle vient de s'ouvrir
  EVT_EMBUSCADE = 256,
  EVT_ARRETE = 512,                                                   // touché par la police : une vie de moins
  EVT_ARBRE = 1024,                                                  // le joueur vient d'écraser un arbre
  EVT_VOLCAN = 2048,                                                 // entré dans la grotte : le monde est sauvé
  EVT_PONT = 8192,                                                   // les tours détruites : le pont-levis s'abaisse
  EVT_RENFORT = 16384,                                               // un tank sort d'un bâtiment de la forteresse
  EVT_GROTTE_FERMEE = 4096,                                          // arrivé à la grille, mais le chef est en vie
  EVT_BOUCLIER = 32768                                               // le bouclier a arrêté un coup, et éclate
};

class Partie {
 public:
  // Le monde doit rester valable pendant toute la partie
  // lieux : un par région (nb au plus NB_CRISTAUX), à garder valables aussi ; gagnes : un bit par région
  void commencer(const pixelroad::Monde& monde, uint32_t graine, const Lieu* lieux, int nb, uint8_t gagnes, const Base& base);
  // Un seul cristal, avec ce nombre de gardiens (tests)
  void commencer(const pixelroad::Monde& monde, uint32_t graine, const Lieu& cristal, const Base& base, int nbGardiens = 0);
  // Postes de contrôle, à garder valables aussi (nullptr : aucun). Après commencer()
  void surveiller(Postes* postes) {
    postes_ = postes;
    chercherMagasins();  // ils laissent la place aux postes
  }
  const Magasins& magasins() const { return magasins_; }
  // Les six cristaux gagnés : le volcan devient le seul lieu (copié), gardé comme un cristal, avec le gros tank chef et les
  // boules de feu ; entrer dans la grotte de sa montagne, le chef détruit, = victoire (GAGNEE + EVT_VOLCAN). Après commencer() ou continuer()
  // versCratere : la grotte mène au cratère (EVT_VOLCAN seulement, puis entrerCratere())
  void viserVolcan(const Lieu& volcan, bool versCratere = false);
  // Le cratère du boss (aventure_cratere.h), à garder valable : vies et munitions pleines, plus rien du monde. Après
  // commencer(), à tout moment ; plus de vie : repartir() y ramène
  // Le boss (aventure_boss.h) y attend. Chaque zone détruite fait apparaître un coffre : un cœur et les munitions pleines,
  // plus un bouclier (1er), un méga-obus (2e) ou les deux (3e)
  void entrerCratere(Cratere& cratere);
  const Boss& boss() const { return boss_; }
  struct CoffreBoss {
    float x, y;
    bool pose, pris;
  };
  // Le dernier : un bouclier de temps en temps, tant que les chenilles tiennent et que le joueur n'en a pas
  static constexpr int COFFRES_BOSS = NB_ZONES_BOSS, COFFRE_BOUCLIER = COFFRES_BOSS - 1;
  const CoffreBoss& coffreBoss(int k) const { return coffresBoss_[k]; }
  bool heurteParBoss() const { return heurte_; }  // pendant cette image : un coup, et le tank recule
  int coffrePris() const { return coffrePris_; }  // pendant cette image : 1 à COFFRES_BOSS, 0 : aucun
  bool auCratere() const { return cratere_ != nullptr; }
  bool auVolcan() const { return volcan_; }
  bool volcanEteint() const { return volcanEteint_; }
  bool grotteOuverte() const { return volcan_ && grotte_; }
  void continuer();  // après GAGNEE
  void repartir();  // de la base, ou de l'entrée du cratère
  void actualiser(float dt, const pixelroad::Commande& commande);

  Etat etat() const { return etat_; }
  const pixelroad::Voiture& tank() const { return tank_; }
  const Lave& lave() const { return lave_; }
  int vies() const { return vies_; }
  uint8_t gagnes() const { return gagnes_; }
  int nbLieux() const { return nb_; }
  const Lieu& lieu(int k) const { return lieux_[k]; }
  int lieuActif() const { return actif_; }  // -1 : aucun
  bool pontLeve() const { return pontLeve_; }  // de la forteresse du lieu actif
  int lieuSorti() const { return sorti_; }  // celui du cristal porté ou tombé, -1 : aucun
  // Le cristal k est à sa place, à prendre
  bool enPlace(int k) const { return !(gagnes_ >> (int)lieux_[k].region & 1) && k != sorti_; }
  float duree() const { return duree_; }  // s de jeu, retours compris
  const Base& base() const { return base_; }
  // Le but : cristal porté (sa place d'origine) ou tombé (là où il est), sinon le plus proche
  const Lieu& cristal() const { return cristal_; }
  EtatCristal etatCristal() const { return etatCristal_; }
  bool cristalPorte() const { return etatCristal_ == EtatCristal::PORTE; }
  float distanceCristal() const;            // px, du tank à cristal()
  float distanceBase() const;               // px, du tank au point de dépôt
  int retours() const { return retours_; }  // à la base, sans vie
  const Combat& combat() const { return combat_; }
  const pixelroad::Police& police() const { return police_; }
  bool tirer();  // false : pas en course, plus d'obus ou trop tôt
  bool poserMine();
  // Coincé (arrêté par le décor, l'eau ou un ennemi il y a peu, ou resté à cet endroit) : remet le tank sur la
  // route libre la plus proche à DEPANNAGE_MIN px au moins, loin de la lave et des ennemis. false : refusé
  bool depanner();
  bool clignote() const {  // vient de perdre une vie ou d'être remis sur la route
    return depuisCoup_ < INTOUCHABLE_S || depuisBrulure_ < 0.5f || depuisDepannage_ < 1;
  }
  bool enFuite() const { return cristalPorte() && actif_ == sorti_ && dansZone(); }  // avec le cristal, dans la zone de la lave
  bool dansLaLave() const { return dansLaLave_; }
  pixelroad::Sol sol() const { return sol_; }
  pixelroad::Region region() const { return region_; }  // où est le tank
  uint16_t evenements() const { return evenements_; }

  bool libre(float x, float y) { return decor_.libre(x, y, lave_); }  // le tank tient en (x, y)
  // Cactus, arbres et buissons écrasés pendant le dernier actualiser() : ecrase(x, y, type) pour chacun (son centre)
  template <class Ecrase>
  void ecrases(Ecrase ecrase) const {
    for (int k = 0; k < nbEcrases_; k++) ecrase(ecrasesX_[k], ecrasesY_[k], ecrasesType_[k]);
  }
  // Maisons écroulées pendant le dernier actualiser() : chute(objet) pour chacune
  // Pièces et coffres ; gain de cette image (coffre : il vient d'en vider un)
  Butin& butin() { return butin_; }
  // Boutique : vrai à l'arrivée du tank sur la zone d'un magasin (il s'arrête)
  bool entreBoutique();
  Achat acheter(Article a);
  Surprise surprise() const { return surprise_; }  // de la dernière boîte mystère
  bool bouclier() const { return bouclier_; }
  void crediter(int pieces) { pieces_ += pieces; }
  void encaisser();  // un coup reçu : le bouclier l'arrête, sinon une vie
  int pieces() const { return pieces_; }
  int gainPieces() const { return gain_; }
  bool coffreOuvert() const { return coffre_; }
  template <class Chute>
  void maisonsTombees(Chute chute) const {
    decor_.chutes(chute);
  }
  // Tests
  void placer(float x, float y, float angle);
  Lave& laveModifiable() { return lave_; }
  Combat& combatModifiable() { return combat_; }
  Boss& bossModifiable() { return boss_; }

 private:
  void perdreVie();
  bool ecraser(float x, float y);  // true : un arbre vient de tomber
  bool dansZone() const;  // du lieu actif
  void choisirLieu();      // le plus proche
  void suivrePoste();
  void chercherMagasins();  // oublie ceux trouvés : lieux ou postes changés
  void suivreMagasins();    // un petit bout de la recherche, et leurs murs
  void suivrePolice(float dt, bool calme);
  void minerPonts();  // une case du monde par image
  void quitterPoste();
  void envoyerRenforts(float dt);
  void suivreBoss(float dt);
  void poserCoffreBoss(int k);
  void subir();  // cœurs ramassés et coups reçus pendant cette image
  Genre genreGardien(int lieu, int g, int nb) const;  // un ou deux gardiens variés par lieu, selon les cristaux gagnés
  void activer(int k);
  bool memeCote(float x, float y) const;  // pas de lave entre le tank et ce point
  bool sur(float x, float y, int marge);  // libre, à plus de marge cases de la lave, loin des ennemis
  void pas(const pixelroad::Commande& c);

  const pixelroad::Monde* monde_ = nullptr;
  Etat etat_ = Etat::ATTENTE;
  pixelroad::Voiture tank_;
  float vitesse_ = 0;  // dans la direction du tank
  pixelroad::Sol sol_ = pixelroad::Sol::ROUTE;
  pixelroad::Region region_ = pixelroad::Region::CAMPAGNE;
  Lave lave_;
  Decor decor_;
  Magasins magasins_;
  Butin butin_;
  EntreeBoutique entree_;
  Surprise surprise_ = Surprise::PIECES;
  uint32_t tirage_ = 1;
  bool bouclier_ = false;
  int pieces_ = 0, gain_ = 0;
  bool coffre_ = false;
  Combat combat_;
  pixelroad::Police police_;
  float enVille_ = 0;  // s
  static constexpr int PONTS_CONNUS = 8;
  float pontsX_[PONTS_CONNUS] = {}, pontsY_[PONTS_CONNUS] = {};  // les dernières entrées minées : pas deux fois de suite
  int prochainPont_ = 0, caseMinee_ = 0;
  int vies_ = VIES;
  float duree_ = 0, reste_ = 0, depuisBrulure_ = 100, depuisCoup_ = 100;
  float xContact_ = 0, yContact_ = 0, depuisContact_ = 0, depuisDepannage_ = 100;
  float xDepannage_ = 0, yDepannage_ = 0;
  int depannages_ = 0;  // de suite
  bool contactConnu_ = false;
  bool dansLaLave_ = false;
  bool glisse_ = false;
  uint16_t evenements_ = 0;
  const Lieu* lieux_ = nullptr;
  int nb_ = 0;
  Lieu unique_;             // tests
  uint8_t gagnes_ = 0;
  bool volcan_ = false, volcanEteint_ = false, grotte_ = false;  // grotte_ : ouverte
  bool versCratere_ = false;
  Cratere* cratere_ = nullptr;
  Boss boss_;
  CoffreBoss coffresBoss_[COFFRES_BOSS] = {};
  int coffrePris_ = 0;
  float avantBouclier_ = 0;
  bool heurte_ = false;
  float recul_ = 0, xRecul_ = 0, yRecul_ = 0;  // s restantes, direction
  float avantEclat_ = 0;  // le boss explose de partout
  bool surSeuil_ = false;   // pour ne l'annoncer qu'en arrivant
  int actif_ = -1;          // lieu actif
  int sorti_ = -1;          // celui du cristal porté ou tombé
  bool horsZone_ = false;   // de la lave, avec le cristal
  uint8_t gardiens_[NB_CRISTAUX] = {};  // encore là, un bit chacun
  uint8_t tours_[NB_CRISTAUX] = {};     // debout, un bit chacune
  bool pontLeve_ = false;                // du lieu actif
  int renforts_ = 0;                     // encore à sortir
  float avantRenfort_ = 0;
  int prochaineSortie_ = 0;
  Ameliorations ameliorations_;
  Lieu cristal_;
  Base base_;
  EtatCristal etatCristal_ = EtatCristal::EN_PLACE;
  uint32_t graine_ = 0;
  int nbGardiens_ = -1;  // tests ; -1 : selon les cristaux gagnés
  int retours_ = 0;
  float depuisDepart_ = 0;  // de la base
  float avantEmbuscade_ = PREMIERE_EMBUSCADE_S;
  Postes* postes_ = nullptr;
  int poste_ = -1;          // le poste proche, fermé
  int coupsBarriere_ = 0;
  static constexpr int MAX_ECRASES_IMAGE = 8;
  float ecrasesX_[MAX_ECRASES_IMAGE] = {}, ecrasesY_[MAX_ECRASES_IMAGE] = {};
  pixelroad::TypeObjet ecrasesType_[MAX_ECRASES_IMAGE] = {};
  float ralenti_ = 0;  // s : un arbre vient de tomber sous le tank du joueur
  int nbEcrases_ = 0;
};

}  // namespace aventure
