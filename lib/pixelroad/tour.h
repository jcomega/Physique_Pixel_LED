#pragma once
// Pixel Road : règles d'un tour de jeu d'un joueur (C++ pur, sans allocation, testé en native).
//   ATTENTE : voiture au départ, chrono arrêté ; il part à la première accélération.
//   COURSE  : 60 s au départ ; pièce +1 point et +3 s, pièce triple 3 points et +3 s, pièce
//             chrono +10 s ; enchaîner les pièces (moins de COMBO_S entre deux) multiplie les
//             points (x2 à la 3e, x3 à la 5e) ; collision -2 s (puis délai avant la suivante),
//             sauf à moins de VITESSE_CHOC_MIN (on touche le garde-corps d'un pont en manœuvrant) ;
//             l'eau, les objets et les voitures du trafic (si le tour en a un) bloquent la
//             voiture ; une voiture du trafic touchée s'arrête ARRET_CHOC_S.
//             Dépannage (Valider ou une tape, seulement juste après avoir touché un obstacle) :
//             la voiture repart à l'arrêt sur la route dégagée la plus proche, sans perdre de temps.
//   FINI    : chrono à zéro.
// La distance parcourue départage les égalités ; le meilleur combo sert au résumé.
#include "monde.h"
#include "police.h"
#include "trafic.h"
#include "voiture.h"

namespace pixelroad {

constexpr float DUREE_TOUR_S = 60;
constexpr float BONUS_PIECE_S = 3;
constexpr float BONUS_CHRONO_S = 10;
constexpr float PENALITE_S = 2;
constexpr float VITESSE_CHOC_MIN = 25;  // px/s : choc plus lent = ni pénalité, ni son (le contact compte)
constexpr float COMBO_S = 3;
constexpr float RAYON_PIECE = 5;     // la voiture ramasse une pièce à moins de 5 px
constexpr int MAX_PRISES = 256;      // pièces ramassées par tour
constexpr float MARGE_DEPANNAGE = 6;   // px : place libre autour du point de dépannage
constexpr float DEPANNAGE_APRES_CONTACT_S = 3;  // dépannage accepté 3 s après un choc...
constexpr float DEPANNAGE_PRES_DU_CHOC = 12;    // ... ou tant que la voiture reste à moins de 12 px du choc
constexpr float RAYON_DEPANNAGE = 56;  // px : route cherchée autour de la voiture, sinon retour au départ
constexpr float LIBRE_DEPANNAGE = 42;  // px : route libre tout droit voulue devant la voiture dépannée
constexpr float DEPANNAGE_REPETE_S = 10;  // redemandé avant ce délai au même endroit : posée plus loin...
constexpr float ECART_DEPANNAGES = 24;     // ... d'autant de px à chaque fois...
constexpr float ECART_DEPANNAGES_MAX = 48;  // ... au plus
constexpr float PIVOT_BLOQUEE = 1.2f;  // rad/s : voiture bloquée qui braque (manœuvre sur place)

enum class Etat : uint8_t { ATTENTE, COURSE, FINI };

// Ce qui s'est passé pendant le dernier actualiser() (sons, affichage)
enum Evenement : uint8_t {
  EVT_PIECE = 1, EVT_TRIPLE = 2, EVT_CHRONO = 4, EVT_COLLISION = 8, EVT_DEPART = 16, EVT_FIN = 32, EVT_DEPANNAGE = 64,
  EVT_POLICE = 128
};

class Tour {
 public:
  // Nouveau tour au départ du monde (le monde doit rester valable pendant tout le tour)
  void commencer(const Monde& monde);
  // Avance de dt secondes (par pas fixes de PAS_S)
  void actualiser(float dt, const Commande& commande);
  // Trafic qui compte comme un obstacle (nullptr : aucun) ; le jeu le fait avancer lui-même.
  // Le dépannage ne le regarde pas (les voitures bougent et s'arrêtent devant le joueur)
  void trafic(Trafic* trafic) { trafic_ = trafic; }

  Etat etat() const { return etat_; }
  const Voiture& voiture() const { return voiture_; }
  float temps() const { return temps_; }          // secondes restantes
  float ecoule() const { return ecoule_; }        // secondes de course (depuis la première accélération)
  int points() const { return points_; }
  int pieces() const { return pieces_; }          // pièces ramassées
  int combo() const { return combo_; }            // pièces enchaînées en cours
  int multiplicateur() const;
  int meilleurCombo() const { return meilleurCombo_; }
  float distance() const { return distance_; }    // px parcourus
  uint8_t evenements() const { return evenements_; }
  Sol sol() const { return sol_; }                // sol sous la voiture
  TypeObjet dernierObstacle() const { return dernierObstacle_; }  // TypeObjet::NB : l'eau
  float tempsDepuisChoc() const { return tempsDepuisChoc_; }
  float tempsDepuisContact() const { return tempsDepuisContact_; }  // dernier obstacle touché (même sans pénalité)

  bool prise(uint32_t cle) const;  // pièce déjà ramassée pendant ce tour ?
  // Pièce non ramassée la plus proche de la voiture, dans les cases à moins de rayonCases de la
  // sienne (flèche vers la pièce) ; false si aucune
  bool piecePlusProche(int rayonCases, Piece& sortie) const;

  // Dépannage (pendant la course, seulement si la voiture a touché un obstacle depuis moins de
  // DEPANNAGE_APRES_CONTACT_S, ou n'a pas quitté l'endroit de ce choc : bloquée, sans pousser) :
  // voiture à l'arrêt sur la route dégagée la plus proche (hors pont), dans le sens de la route, du
  // côté où elle peut rouler ; plus loin si on le redemande aussitôt ; au départ si rien autour.
  // false sinon (rien ne change)
  bool depanner();

  // Pose la voiture à l'arrêt en (x, y, angle), sans rien changer d'autre (tests, dépannage)
  void placer(float x, float y, float angle);

  // Règles, publiques pour les tests (appelées par actualiser())
  void ramasser(const Piece& p);
  void heurter(uint32_t cleObstacle, float vitesse);  // vitesse de la voiture au choc (px/s)
  // Capturé par la police (Police::capture()) : -PENALITE_POLICE_S, pendant la course seulement
  void capturer();
  // Collision de la voiture placée en (x, y, angle) : 0 si rien, sinon une clé (eau ou objet)
  uint32_t collision(float x, float y, float angle);

 private:
  void pas(const Commande& c);
  void chargerVoisinage(int32_t ci, int32_t cj);

  const Monde* monde_ = nullptr;
  Trafic* trafic_ = nullptr;
  bool sansTrafic_ = false;  // pendant le dépannage
  Etat etat_ = Etat::ATTENTE;
  Voiture voiture_;
  Sol sol_ = Sol::ROUTE;
  float temps_ = DUREE_TOUR_S, ecoule_ = 0, reste_ = 0;
  int points_ = 0, pieces_ = 0, combo_ = 0, meilleurCombo_ = 0;
  float dernierePiece_ = -100;
  float distance_ = 0;
  uint8_t evenements_ = 0;
  bool poseLibre_ = true;       // la voiture ne touche aucun obstacle là où elle est
  uint32_t contact_ = 0;        // obstacle touché en ce moment (même choc = une seule pénalité)
  float delaiChoc_ = 0;         // pas de nouvelle pénalité avant la fin de ce délai
  float tempsDepuisChoc_ = 100;
  float tempsDepuisContact_ = 100;
  float xContact_ = 0, yContact_ = 0;
  int depannages_ = 0;  // de suite au même endroit
  float xDepannage_ = 0, yDepannage_ = 0, finDepannage_ = 0;  // dernier dépannage (endroit, ecoule_)
  bool contactConnu_ = false;  // un choc depuis le début du tour ou le dernier dépannage
  TypeObjet dernierObstacle_ = TypeObjet::NB;

  uint32_t prises_[MAX_PRISES];
  int nbPrises_ = 0;

  // Décor et pièces des 3 x 3 cases autour de la voiture (rechargés quand elle change de case)
  struct Voisine {
    int32_t i = 0, j = 0;
    bool valide = false;
    Objet objets[MAX_OBJETS];
    int nbObjets = 0;
    Piece pieces[2];
    int nbPieces = 0;
  };
  Voisine voisines_[9];
};

// Même recherche que Tour::piecePlusProche(), étalée : une rangée de cases par appel (sur
// l'ESP32, les 81 cases d'un coup prennent ~8 ms : petite saccade). Position de la voiture prise
// au début de chaque passage
class RecherchePiece {
 public:
  // Une rangée ; true quand un passage complet vient de finir (trouvee() et piece() à jour)
  bool avancer(const Tour& tour, const Monde& monde, int rayonCases);
  bool trouvee() const { return trouvee_; }
  const Piece& piece() const { return piece_; }

 private:
  int rangee_ = 0;  // 0 : nouveau passage
  int32_t ci_ = 0, cj_ = 0;
  float x_ = 0, y_ = 0, meilleure_ = -1;
  Piece enCours_;
  bool trouvee_ = false;
  Piece piece_;
};

}  // namespace pixelroad
