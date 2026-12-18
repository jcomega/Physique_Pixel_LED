#include "jeu_plateau.h"

#include "dessin_plateau.h"
#include "sons.h"

namespace {
const int TAILLES_PX[3] = {8, 9, 10};
const char* const SON_PION = "/sons/pion_b.wav";  // pion posé

// Couleurs des joueurs 1 à 4 (les mêmes que data/index.html) ; 0 = sans téléphone (blanc)
const uint8_t COULEURS[noyau::Reseau::MAX_JOUEURS + 1][3] = {
    {255, 255, 255}, {255, 64, 64}, {64, 160, 255}, {64, 255, 64}, {255, 208, 0}};
}  // namespace

void JeuPlateau::init(noyau::Contexte& contexte) {
  c_ = &contexte;
  auto& g = c_->ecran->gfx();
  depart_ = g.color565(0, 120, 30);
  arrivee_ = g.color565(150, 110, 0);
  blanc_ = g.color565(255, 255, 255);
  gris_ = g.color565(90, 90, 90);
  jaune_ = g.color565(255, 200, 0);
  noyau::sons::charger(*c_->stockage, *c_->arene, noyau::sons::VICTOIRE, sonVictoire_);
  noyau::sons::charger(*c_->stockage, *c_->arene, noyau::sons::FLECHE, sonFleche_);
  noyau::sons::charger(*c_->stockage, *c_->arene, noyau::sons::DE, sonDe_);
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_PION, sonPion_);
  etat_ = Etat::ChoixTaille;
  annoncerTaille();
}

void JeuPlateau::fin() { c_->audio->arreter(); }  // le son vient de l'arène

uint16_t JeuPlateau::couleurJoueur(uint8_t joueur) const {
  const uint8_t* c = COULEURS[joueur <= noyau::Reseau::MAX_JOUEURS ? joueur : 0];
  return c_->ecran->gfx().color565(c[0], c[1], c[2]);
}

// ---------- Déroulement ----------
void JeuPlateau::annoncerTaille() {
  const plateau::Geometrie g = plateau::Geometrie::pour(TAILLES_PX[indiceTaille_]);
  char texte[96];
  snprintf(texte, sizeof(texte), "Plateau : cases de %d px (%d x %d) — ◀ ▶ puis Valider", TAILLES_PX[indiceTaille_],
           g.cases, g.cases);
  c_->reseau->texteTous(texte);
}

void JeuPlateau::nouvellePartie() {
  geometrie_ = plateau::Geometrie::pour(TAILLES_PX[indiceTaille_]);
  // Participants : les téléphones connectés maintenant, dans l'ordre J1 -> J4
  nbParticipants_ = 0;
  for (uint8_t j = 1; j <= noyau::Reseau::MAX_JOUEURS; j++)
    if (c_->reseau->connecte(j)) participants_[nbParticipants_++] = j;
  if (nbParticipants_ == 0) participants_[nbParticipants_++] = 0;  // sans téléphone : un joueur
  for (int& p : positions_) p = 0;
  tour_ = 0;
  c_->reseau->texteTous("Posez vos pions sur la case verte (en bas à gauche)");
  commencerTour();
}

void JeuPlateau::commencerTour() {
  etat_ = Etat::Lancer;
  const uint8_t j = joueurDuTour();
  if (j) c_->reseau->texte(j, "À toi ! Lance le dé");
}

void JeuPlateau::lancerDe() {
  valeurDe_ = 1 + esp_random() % 6;
  cible_ = plateau::avancer(geometrie_, positions_[tour_], valeurDe_);
  etat_ = Etat::Deplacer;
  c_->reseau->deTous(valeurDe_);
  noyau::sons::jouer(*c_->audio, sonDe_, noyau::sons::DUREE_DE_MS);
  const uint8_t j = joueurDuTour();
  char texte[80];
  snprintf(texte, sizeof(texte), "J%u a fait %d", j, valeurDe_);
  c_->reseau->texteTous(texte);
  if (j) {
    snprintf(texte, sizeof(texte), "%d : pose ton pion sur la case qui clignote, puis Valider", valeurDe_);
    c_->reseau->texte(j, texte);
  }
}

void JeuPlateau::confirmerPion() {
  positions_[tour_] = cible_;
  if (plateau::estArrive(geometrie_, cible_)) {
    etat_ = Etat::Gagne;
    char texte[64];
    snprintf(texte, sizeof(texte), "J%u gagne ! Valider = rejouer, dé = taille", joueurDuTour());
    c_->reseau->texteTous(texte);
    noyau::sons::jouer(*c_->audio, sonVictoire_);
    return;
  }
  noyau::sons::jouer(*c_->audio, sonPion_);
  tour_ = (tour_ + 1) % nbParticipants_;
  commencerTour();
}

void JeuPlateau::evenement(const noyau::Evenement& e) {
  using noyau::TypeEvenement;
  // Seul le joueur du tour joue (n'importe qui s'il n'y a pas de téléphone)
  const bool duJoueur = joueurDuTour() == 0 || e.joueur == joueurDuTour();
  switch (etat_) {
    case Etat::ChoixTaille:
      if (e.type == TypeEvenement::Gauche || e.type == TypeEvenement::Haut) {
        indiceTaille_ = (indiceTaille_ + 2) % 3;
        annoncerTaille();
        noyau::sons::jouer(*c_->audio, sonFleche_);
      } else if (e.type == TypeEvenement::Droite || e.type == TypeEvenement::Bas) {
        indiceTaille_ = (indiceTaille_ + 1) % 3;
        annoncerTaille();
        noyau::sons::jouer(*c_->audio, sonFleche_);
      } else if (e.type == TypeEvenement::Valider || e.type == TypeEvenement::Bouton) {
        nouvellePartie();
      }
      break;
    case Etat::Lancer:
      if ((e.type == TypeEvenement::De || e.type == TypeEvenement::Bouton) && duJoueur) lancerDe();
      break;
    case Etat::Deplacer:
      if ((e.type == TypeEvenement::Valider || e.type == TypeEvenement::Bouton) && duJoueur) confirmerPion();
      break;
    case Etat::Gagne:
      if (e.type == TypeEvenement::Valider || e.type == TypeEvenement::Bouton) {
        nouvellePartie();
      } else if (e.type == TypeEvenement::De) {
        etat_ = Etat::ChoixTaille;
        annoncerTaille();
      }
      break;
  }
}

void JeuPlateau::actualiser(uint32_t) {
  if (etat_ != Etat::Lancer && etat_ != Etat::Deplacer) return;
  // Joueur du tour parti : il passe son tour (s'il reste quelqu'un de connecté)
  if (joueurDuTour() == 0 || c_->reseau->connecte(joueurDuTour())) return;
  for (int i = 1; i < nbParticipants_; i++) {
    const int suivant = (tour_ + i) % nbParticipants_;
    if (c_->reseau->connecte(participants_[suivant])) {
      tour_ = suivant;
      commencerTour();
      return;
    }
  }
}

// ---------- Dessin ----------
void JeuPlateau::dessiner() {
  auto& g = c_->ecran->gfx();
  g.setTextSize(1);
  char texte[32];
  if (etat_ == Etat::ChoixTaille) {
    const int px = TAILLES_PX[indiceTaille_];
    const plateau::Geometrie geo = plateau::Geometrie::pour(px);
    g.setTextColor(jaune_);
    g.setCursor(43, 8);
    g.print("PLATEAU");
    g.setTextColor(gris_);
    g.setCursor(16, 28);
    g.print("TAILLE DES CASES");
    g.fillTriangle(14, 56, 22, 48, 22, 64, blanc_);  // ◀ 9 PX ▶
    g.fillTriangle(113, 56, 105, 48, 105, 64, blanc_);
    g.setTextSize(2);
    g.setTextColor(blanc_);
    snprintf(texte, sizeof(texte), "%d PX", px);
    g.setCursor((noyau::Ecran::LARGEUR - (int16_t)strlen(texte) * 12) / 2, 49);
    g.print(texte);
    g.setTextSize(1);
    snprintf(texte, sizeof(texte), "%d x %d CASES", geo.cases, geo.cases);
    g.setTextColor(gris_);
    g.setCursor((noyau::Ecran::LARGEUR - (int16_t)strlen(texte) * 6) / 2, 74);
    g.print(texte);
    // Aperçu : deux cases à la vraie taille, celle de droite qui clignote
    const int16_t x0 = 64 - px, y0 = 88;
    g.drawRect(x0, y0, 2 * px + 1, px + 1, gris_);
    g.drawFastVLine(x0 + px, y0, px + 1, gris_);
    if (noyau::clignoteAllume()) g.fillRect(x0 + px + 1, y0 + 1, px - 1, px - 1, blanc_);
    g.setTextColor(gris_);
    g.setCursor(10, 112);
    g.print("VALIDER POUR JOUER");
    return;
  }

  // Plateau : départ en vert, arrivée en or, grille à la couleur du joueur du tour
  const plateau::Geometrie& geo = geometrie_;
  noyau::remplirCase(*c_->ecran, geo, plateau::caseDuParcours(geo, 0), depart_);
  noyau::remplirCase(*c_->ecran, geo, plateau::caseDuParcours(geo, plateau::derniereCase(geo)), arrivee_);
  noyau::dessinerGrille(*c_->ecran, geo, etat_ == Etat::Gagne ? gris_ : couleurJoueur(joueurDuTour()));
  if (etat_ == Etat::Deplacer && noyau::clignoteAllume()) {
    noyau::remplirCase(*c_->ecran, geo, plateau::caseDuParcours(geo, cible_), couleurJoueur(joueurDuTour()));
  }
  if (etat_ == Etat::Gagne) {
    // Cadre au centre : « J2 GAGNE ! »
    snprintf(texte, sizeof(texte), joueurDuTour() ? "J%u GAGNE !" : "GAGNE !", joueurDuTour());
    const int16_t largeur = (int16_t)strlen(texte) * 12 + 12;
    const int16_t x = (noyau::Ecran::LARGEUR - largeur) / 2, y = 50;
    const uint16_t couleur = couleurJoueur(joueurDuTour());
    g.fillRect(x, y, largeur, 26, 0);
    g.drawRect(x, y, largeur, 26, couleur);
    g.setTextSize(2);
    g.setTextColor(couleur);
    g.setCursor(x + 6, y + 6);
    g.print(texte);
    g.setTextSize(1);
  }
}
