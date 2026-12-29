#pragma once
// Jeu « AVENTURE » (étape 18 du PLAN) : explorer le monde de Pixel Road en tank et le sauver d'un volcan.
// Copie de LAVE RUSH (src/jeux/laverush) à l'origine ; règles dans lib/aventure.
// Six cristaux, un par région, à ramener un par un ; chacun améliore le tank (lib/aventure/aventure_quete.h). La partie
// est sauvegardée à chaque cristal gagné (memoire_aventure.h).
//   1. Attente : continuer l'aventure sauvegardée ou en commencer une autre (▲ ▼, à confirmer), Valider = jouer ; celui
//      qui valide conduit (pilote_). Préparation : fin de la recherche des six lieux (quelques secondes).
//   2. Course : on part de la base, un petit château. La flèche mène au cristal manquant le plus proche, au bout
//      d'un parcours entre des murs de lave. Le prendre réveille la lave : s'enfuir, puis le ramener à la base (la flèche la montre).
//      La base recharge vies et munitions, et les ennemis n'y entrent pas.
//      Télécommande : joystick gauche vertical = avancer et reculer, droit horizontal = tourner (le tank pivote
//      sur place), levier vers le haut = obus, vers le bas = mine ; téléphone : flèches gardées enfoncées,
//      Valider = obus, dé = mine. Coincé : bouton de la télécommande, tape sur le plateau ou BOOT.
//      Caisses surprises et tanks ennemis comme dans LAVE RUSH. Postes de contrôle : lib/aventure/aventure_postes.h.
//   3. Plus de vies : 2,5 s puis retour à la base, 5 vies ; un cristal porté est tombé en route (voir partie.h).
//   4. Cristal déposé : Valider = repartir chercher les autres. Les six : direction le volcan.
//   5. Le volcan, loin de la base : une montagne sur une île, un seul pont, 6 gardiens, des boules de feu, et un gros tank chef devant sa
//      grotte. Le chef détruit, la grille s'ouvre : elle mène au cratère du boss final. Le boss détruit, la partie est gagnée. « ESSAI VOLCAN » sur l'accueil (entraînement, gardé) y va directement sans toucher à la sauvegarde.
//   6. Le cratère du boss final (aventure_cratere.h, aventure_boss.h) : « ESSAI VOLCAN » y mène par la grotte, « ESSAI BOSS » tout
//      de suite. Une vraie partie se termine encore en entrant dans la grotte, tant que le boss n'est pas fait.
// Pilote déconnecté = pause ; il revient, ou un autre valide et prend sa place.
// Sans téléphone ni télécommande (BOOT) : à l'inclinaison, le tank va vers le côté le plus bas.
// Image entière préparée en mémoire puis envoyée (pleinEcran()). Mesures sur le port série toutes les 2 s.
#include "camera.h"
#include "aventure_chenilles.h"
#include "aventure_cratere.h"
#include "aventure_gardes.h"
#include "aventure_jour.h"
#include "effets.h"
#include "jeu.h"
#include "aventure_partie.h"
#include "aventure_quete.h"
#include "synthese.h"
#include "telecommande.h"
#include "toile.h"
#include "tuiles.h"

class JeuAventure : public noyau::Jeu {
 public:
  JeuAventure() : toile_(noyau::Ecran::LARGEUR, noyau::Ecran::HAUTEUR) {}

  void init(noyau::Contexte& contexte) override;
  void evenement(const noyau::Evenement& evenement) override;
  void actualiser(uint32_t dtMs) override;
  void dessiner() override;
  void fin() override;
  bool pleinEcran() const override { return true; }

 private:
  enum class Phase : uint8_t { Attente, Confirmer, Preparation, Course, Pause, Perdu, Gagne, Fini, Boutique, Descente };
  static constexpr uint8_t MAX_JOUEURS = noyau::Reseau::MAX_JOUEURS;

  void accueil();
  void nouveauMonde(uint32_t graine, uint8_t cristaux);
  void chercherLieux(uint32_t budgetUs);  // un peu à chaque image
  void preparer(uint8_t pilote);          // finit la recherche, puis commence
  bool chercherPostes();                  // false : finie
  void gagner();                          // cristal déposé : sauvegarde
  void suivreRegion(float dt);            // nom de la région en y entrant
  bool tousLesCristaux() const { return cristaux_ == aventure::TOUS_LES_CRISTAUX; }
  bool chercherVolcan(uint32_t budgetUs);  // true : recherche finie. Les six lieux des cristaux doivent être connus
  void allerAuVolcan();
  void descendre();        // l'écran s'assombrit, puis arriverAuCratere()
  void arriverAuCratere();
  void peindreCratere(uint32_t budgetUs);
  void origine(int32_t& ox, int32_t& oy) const;  // coin de l'image, dans le monde ou le cratère
  void sauverLeMonde();
  void dessinerFin(int32_t ox, int32_t oy);  // les six cristaux plongent, puis le message
  bool enTour() const { return phase_ >= Phase::Course; }
  void preparerDepart();
  void commencer(uint8_t pilote);
  void lancerSons();  // moteur et lave, en boucle
  void repartir();
  void prendre(uint8_t pilote);
  pixelroad::Commande lireCommande() const;
  void lireLevier();
  void depanner();
  void utiliser(bool canon);  // tire ou pose une mine
  void jouerSon(const noyau::Son& son, uint8_t voix, float volume);
  void creerSonVide();
  void sonsDuCombat(uint16_t evenements, bool effetPris);
  void sonsDeLaLave(float dt);
  void sonDesBoules();
  void nuit(int32_t ox, int32_t oy);  // assombrit le sol, puis phares et lumières des postes
  void sirene();  // de la police, à la place du grondement de la lave (même voix)
  void dessinerMunitions();
  void dessinerCristaux(int32_t ox, int32_t oy);  // à sa place ou porté, et la flèche vers lui

  void preparerTuiles();
  void assembler(int32_t ox, int32_t oy);
  void cadre(int16_t y, int16_t hauteur);
  void texteCentre(int16_t y, const char* texte, uint16_t couleur);
  void journal();

  noyau::Contexte* c_ = nullptr;
  pixelroad::Monde monde_;
  aventure::Partie partie_;
  aventure::RechercheLieu recherche_;
  aventure::LieuxGardes gardes_;
  aventure::RechercheLieu volcan_;
  bool volcanLance_ = false, volcanPartout_ = false;
  bool essai_ = false;  // « ESSAI VOLCAN » (entraînement) : rien n'est écrit dans la mémoire
  bool lieuxGardes_ = false;  // ceux de ce monde sont déjà dans la mémoire
  void garderLieux();
  void garderPieces();
  bool boursePrise_ = false;  // les pièces de la mémoire sont dans la partie : on peut les réécrire
  int piecesGardees_ = 0;
  aventure::Postes postes_;  // de contrôle, sur les grandes routes
  pixelroad::Tuiles tuiles_;
  pixelroad::Camera camera_;
  pixelroad::Annonces annonces_;  // contenu des caisses
  pixelroad::Poussiere poussiere_;
  aventure::Obscurite obscurite_;  // cycle jour / nuit, selon la durée de jeu
  aventure::TracesChenilles traces_;  // peintes dans les tuiles du sol
  noyau::Toile toile_;
  uint16_t* image_ = nullptr;
  uint16_t* forteresse_ = nullptr;  // celle du lieu actif, dessinée une fois puis recopiée
  uint16_t *montagne_ = nullptr, *ile_ = nullptr;  // du volcan, préparées au lancement
  aventure::Cratere cratere_;       // du boss : peint une fois, avant d'y arriver
  uint16_t* fondCratere_ = nullptr;
  bool versBoss_ = false;           // « ESSAI BOSS » : directement dans le cratère
  aventure::ImagesBoss* imagesBoss_ = nullptr;
  void sonDuBoss(int k, uint32_t dureeMs);  // k : BOSS_ARRIVE... ; les petits bruits se taisent pendant dureeMs
  void suivreBoss();                // sons, messages et journal
  bool bossExplose() const { return partie_.auCratere() && partie_.boss().actif() && partie_.boss().zone() == aventure::ZoneBoss::DETRUIT; }
  void dessinerBoss(int32_t ox, int32_t oy);
  float lueur_ = 1;                 // 0 : écran noir (descente et arrivée)
  int32_t iForteresse_ = INT32_MAX, jForteresse_ = 0;  // laquelle
  void dessinerFort(int32_t ox, int32_t oy);
  uint16_t eau_[4] = {};   // nuances d'eau de l'image en cours
  float temps_ = 0;        // secondes depuis le début (animations)
  float chenilles_ = 0;    // px parcourus (dessin des chenilles)
  uint32_t graine_ = 0;
  uint8_t cristaux_ = 0;   // gagnés, un bit par région
  aventure::Sauvegarde sauvegarde_;
  enum Choix : uint8_t { CONTINUER, NOUVELLE, ESSAI, ESSAI_BOSS, NB_CHOIX };
  uint8_t choix_ = CONTINUER;  // de l'accueil
  // Boutique d'un magasin : le jeu est en pause
  void ouvrirBoutique();
  void evenementBoutique(const noyau::Evenement& e);
  void dessinerBoutique();
  uint8_t article_ = 0;  // NB_ARTICLES = sortir
  const char* reponse_ = nullptr;
  uint16_t couleurReponse_ = 0;
  int ecart_ = 0;  // pièces en moins (ou en plus) au dernier achat, montrées à côté du compteur
  uint32_t ouverte_ = 0;  // millis() : Valider ignoré juste après l'arrivée
  int region_ = -1, regionVue_ = -1;
  uint8_t genresVus_ = 1;  // un bit par aventure::Genre déjà annoncé (pas le tank ordinaire)
  float depuisRegion_ = 0, nomRegion_ = 0;  // s

  Phase phase_ = Phase::Attente;
  uint8_t pilote_ = 0;  // numéro du joueur (0 = sans téléphone)
  uint32_t finPhase_ = 0;
  telecommande::Poussees levier_;  // une action par poussée du levier

  noyau::Son sonMoteur_, sonBrulure_, sonMort_, sonVictoire_, sonCanon_, sonTirEnnemi_, sonImpact_, sonMur_, sonMine_,
      sonPosee_, sonCoeur_, sonVide_, sonDepannage_, sonCaisse_, sonLave_, sonVapeur_, sonArbre_, sonPerdu_, sonSirene_, sonBoule_, sonChef_, sonMonde_;
  noyau::Son sonsBoss_[7];
  bool bossVise_ = false;           // le trait rouge est là : son déjà lancé
  uint32_t finBoule_ = 0, finChef_ = 0, prochainEclat_ = 0;
  int eclat_ = 0;                   // le boss explose : numéro de l'explosion
  float partBoule_ = 1;
  bool sirene_ = false;
  float volumeLave_ = 0;

  // Mesures (remises à zéro toutes les 2 s)
  uint32_t debutMesure_ = 0, nbUrgences_ = 0;
  uint32_t usLogiqueMax_ = 0, usLaveMax_ = 0, usTuilesMax_ = 0, usNuitMax_ = 0;
};
