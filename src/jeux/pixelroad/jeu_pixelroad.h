#pragma once
// Jeu « Pixel Road » (étape 10) : conduire une voiture vue de dessus dans un monde procédural
// infini (lib/pixelroad) et ramasser un maximum de pièces avant la fin du chrono.
// Étape 1c-1 (en cours) : le monde qui défile et la voiture qu'on conduit, un seul tour.
//   - Carte fixe (nord en haut), caméra centrée sur la voiture.
//   - Commandes : flèches des téléphones gardées enfoncées (▲ accélère, ▼ freine puis recule,
//     ◀ ▶ tournent) ou inclinaison de la table (choix par COMMANDE_INCLINAISON dans le .cpp,
//     l'écran de choix viendra en 1c-2).
//   - Le chrono part à la première accélération ; à la fin, Valider (ou BOOT) = nouveau monde.
//   - Pendant la course, Valider (ou BOOT) = dépannage : la voiture repart de la route la plus
//     proche, contre 2 s (si elle est coincée).
// Image entière préparée en mémoire (tuiles du décor + pièces + voiture + texte), puis
// envoyée d'un coup (pleinEcran()). Mesures sur le port série toutes les 2 s.
#include "jeu.h"
#include "toile.h"
#include "tour.h"
#include "tuiles.h"

class JeuPixelRoad : public noyau::Jeu {
 public:
  JeuPixelRoad() : toile_(noyau::Ecran::LARGEUR, noyau::Ecran::HAUTEUR) {}

  void init(noyau::Contexte& contexte) override;
  void evenement(const noyau::Evenement& evenement) override;
  void actualiser(uint32_t dtMs) override;
  void dessiner() override;
  bool pleinEcran() const override { return true; }

 private:
  void nouveauMonde();
  pixelroad::Commande lireCommande() const;
  void preparerTuiles();
  void assembler(int32_t ox, int32_t oy);
  void dessinerPieces(int32_t ox, int32_t oy);
  void dessinerVoiture(int32_t ox, int32_t oy);
  void dessinerTextes();
  void journal();

  noyau::Contexte* c_ = nullptr;
  pixelroad::Monde monde_;
  pixelroad::Tour tour_;
  pixelroad::Tuiles tuiles_;
  noyau::Toile toile_;
  uint16_t* image_ = nullptr;
  float temps_ = 0;  // secondes depuis le début (animations)
  float finDepannage_ = -1;  // « -2 s » affiché jusqu'à ce temps

  // Mesures (remises à zéro toutes les 2 s)
  uint32_t debutMesure_ = 0, nbImages_ = 0;
  uint32_t usTuiles_ = 0, usUrgence_ = 0, nbUrgences_ = 0, finiesAvant_ = 0;
  uint32_t usAssemblage_ = 0, usEnvoi_ = 0;
};
