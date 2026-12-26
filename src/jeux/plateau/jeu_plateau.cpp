#include "jeu_plateau.h"

#include "sons.h"
#include "journal.h"

using plateau::couleur565;

namespace {
const char* const SON_PION = "/sons/pion_b.wav";    // pion posé
// dice1.wav : le dé est d'abord secoué (presque inaudible), puis tombe sur la table : on ne joue que cela
constexpr uint32_t DEBUT_LANCER_MS = 2550, DUREE_LANCER_MS = 1150;
const char* const SON_BONUS = "/sons/bonus.wav";    // case bonus
const char* const SON_BRULURE = "/sons/brulure.wav";  // pion touché par la lave

constexpr uint32_t DELAI_APPUI_MS = 600;  // un double appui ne lance pas le dé puis confirme d'un coup

constexpr uint16_t NOIR = 0, BLANC = 0xFFFF;
constexpr uint16_t GRIS = couleur565(110, 110, 110), JAUNE = couleur565(255, 200, 0);

// Couleurs des joueurs 1 à 4 (les mêmes que data/index.html) ; 0 = sans téléphone (blanc)
const uint8_t COULEURS[noyau::Reseau::MAX_JOUEURS + 1][3] = {
    {255, 255, 255}, {255, 64, 64}, {64, 160, 255}, {64, 255, 64}, {255, 208, 0}};

// Couleur d'un joueur, plus ou moins forte (0 à 255)
uint16_t couleurJoueur(uint8_t joueur, int force = 255) {
  const uint8_t* c = COULEURS[joueur <= noyau::Reseau::MAX_JOUEURS ? joueur : 0];
  return couleur565(c[0] * force / 255, c[1] * force / 255, c[2] * force / 255);
}
}  // namespace

void JeuPlateau::init(noyau::Contexte& contexte) {
  c_ = &contexte;
  image_ = c_->arene->allouer<uint16_t>((size_t)noyau::Ecran::LARGEUR * noyau::Ecran::HAUTEUR);
  if (!image_) {
    noyau::journal.println("[plateau] memoire insuffisante");
    quitter();
    return;
  }
  toile_.attacher(image_);
  noyau::sons::charger(*c_->stockage, *c_->arene, noyau::sons::VICTOIRE, sonVictoire_);
  noyau::sons::charger(*c_->stockage, *c_->arene, noyau::sons::DE, sonDe_);
  const uint32_t debut = sonDe_.frequence * DEBUT_LANCER_MS / 1000;
  if (debut < sonDe_.trames) {
    sonDe_.donnees += (size_t)debut * sonDe_.canaux;
    sonDe_.trames -= debut;
  }
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_PION, sonPion_);
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_BONUS, sonBonus_);
  noyau::sons::charger(*c_->stockage, *c_->arene, SON_BRULURE, sonBrulure_);
  c_->reseau->texteTous("Plateau : Valider pour jouer");
}

void JeuPlateau::fin() { c_->audio->arreter(); }  // le son vient de l'arène

// ---------- Déroulement ----------
void JeuPlateau::nouvellePartie() {
  const uint32_t graine = esp_random();
  carte_.generer(graine);
  noyau::journal.printf("[plateau] carte %lu : chemin de %d cases\n", (unsigned long)graine, carte_.longueur());
  // Participants : les téléphones connectés maintenant, dans l'ordre J1 -> J4
  nbParticipants_ = 0;
  for (uint8_t j = 1; j <= noyau::Reseau::MAX_JOUEURS; j++)
    if (c_->reseau->connecte(j)) participants_[nbParticipants_++] = j;
  if (nbParticipants_ == 0) participants_[nbParticipants_++] = 0;  // sans téléphone : un joueur
  for (int& p : positions_) p = 0;
  tour_ = 0;
  c_->reseau->texteTous("Posez vos pions sur la case blanche");
  commencerTour();
}

void JeuPlateau::commencerTour(bool bonus) {
  etat_ = Etat::Lancer;
  debutEtat_ = millis();
  const uint8_t j = joueurDuTour();
  if (j) c_->reseau->texte(j, bonus ? "Case bonus ! Relance le dé" : "À toi ! Lance le dé");
}

void JeuPlateau::passerA(int suivant) {
  if (suivant <= tour_) {
    carte_.tourDeLave();
    noyau::journal.printf("[plateau] lave : %d cases, %d annoncees\n", carte_.nbLave(), carte_.nbAnnoncees());
  }
  tour_ = suivant;
  tourAFinir_ = false;
  reculerPions();
}

void JeuPlateau::reculerPions() {
  for (int i = 0; i < nbParticipants_; i++) {
    if (!carte_.brulee(positions_[i])) continue;
    const uint8_t j = participants_[i];
    cible_ = carte_.reculer(positions_[i]);
    noyau::journal.printf("[plateau] lave : J%u recule de la case %d a la case %d\n", j, positions_[i], cible_);
    if (j && !c_->reseau->connecte(j)) {  // joueur parti : sans confirmation
      positions_[i] = cible_;
      continue;
    }
    touche_ = i;
    etat_ = Etat::Reculer;
    debutEtat_ = millis();
    noyau::sons::jouer(*c_->audio, sonBrulure_);
    char texte[80];
    snprintf(texte, sizeof(texte), "Lave ! J%u recule", j);
    c_->reseau->texteTous(texte);
    if (j) c_->reseau->texte(j, "Lave ! Recule ton pion sur la case qui clignote, puis Valider");
    return;
  }
  if (tourAFinir_) passerA((tour_ + 1) % nbParticipants_);
  else commencerTour();
}

void JeuPlateau::confirmerRecul() {
  positions_[touche_] = cible_;
  noyau::sons::jouer(*c_->audio, sonPion_);
  reculerPions();
}

void JeuPlateau::lancerDe() {
  valeurDe_ = 1 + esp_random() % 6;
  cible_ = carte_.avancer(positions_[tour_], valeurDe_);
  etat_ = Etat::Deplacer;
  debutEtat_ = millis();
  c_->reseau->deTous(valeurDe_);
  noyau::sons::jouer(*c_->audio, sonDe_, DUREE_LANCER_MS);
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
  if (carte_.arrive(cible_)) {
    etat_ = Etat::Gagne;
    debutEtat_ = millis();
    char texte[64];
    snprintf(texte, sizeof(texte), "J%u gagne ! Valider = rejouer", joueurDuTour());
    c_->reseau->texteTous(texte);
    noyau::sons::jouer(*c_->audio, sonVictoire_);
    return;
  }
  if (carte_.bonus(cible_)) {
    noyau::sons::jouer(*c_->audio, sonBonus_);
    commencerTour(true);  // le même joueur relance
    return;
  }
  if (!carte_.brulee(cible_)) noyau::sons::jouer(*c_->audio, sonPion_);
  tourAFinir_ = true;
  reculerPions();  // s'il s'est arrêté sur la lave ; puis au joueur suivant
}

void JeuPlateau::evenement(const noyau::Evenement& e) {
  using noyau::TypeEvenement;
  // Seul le joueur qui doit agir joue (n'importe qui s'il n'y a pas de téléphone)
  const bool duJoueur = joueurActif() == 0 || e.joueur == joueurActif();
  const bool valider = (e.type == TypeEvenement::Valider || e.type == TypeEvenement::Bouton) &&
                       millis() - debutEtat_ >= DELAI_APPUI_MS;
  switch (etat_) {
    case Etat::Attente:
    case Etat::Gagne:
      if (valider) nouvellePartie();
      break;
    case Etat::Lancer:
      if ((e.type == TypeEvenement::De || valider) && duJoueur) lancerDe();
      break;
    case Etat::Deplacer:
      if (valider && duJoueur) confirmerPion();
      break;
    case Etat::Reculer:
      if (valider && duJoueur) confirmerRecul();
      break;
  }
}

void JeuPlateau::actualiser(uint32_t) {
  if (etat_ == Etat::Reculer) {  // joueur parti pendant son recul : sans confirmation
    if (joueurActif() && !c_->reseau->connecte(joueurActif())) confirmerRecul();
    return;
  }
  if (etat_ != Etat::Lancer && etat_ != Etat::Deplacer) return;
  // Joueur du tour parti : il passe son tour (s'il reste quelqu'un de connecté)
  if (joueurDuTour() == 0 || c_->reseau->connecte(joueurDuTour())) return;
  for (int i = 1; i < nbParticipants_; i++) {
    const int suivant = (tour_ + i) % nbParticipants_;
    if (c_->reseau->connecte(participants_[suivant])) {
      passerA(suivant);
      return;
    }
  }
}

// ---------- Dessin ----------
void JeuPlateau::centrer(int16_t y, const char* texte, uint16_t couleur) {
  toile_.texteContour((noyau::Ecran::LARGEUR - toile_.largeurTexte(texte)) / 2, y, texte, couleur, NOIR);
}

void JeuPlateau::dessiner() {
  if (!image_) return;
  const uint32_t ms = millis();
  if (etat_ == Etat::Attente) {
    toile_.fillScreen(NOIR);
    toile_.setTextSize(2);
    centrer(24, "PLATEAU", JAUNE);
    toile_.setTextSize(1);
    // Joueurs connectés : un carré plein à leur couleur
    for (uint8_t j = 1; j <= noyau::Reseau::MAX_JOUEURS; j++) {
      const int16_t x = 64 - 42 + (j - 1) * 24;
      if (c_->reseau->connecte(j)) toile_.fillRect(x, 58, 12, 12, couleurJoueur(j));
      else toile_.drawRect(x, 58, 12, 12, GRIS);
    }
    centrer(96, "VALIDER POUR JOUER", GRIS);
    c_->ecran->envoyerImage(image_);
    return;
  }

  plateau::dessinerCarte(image_, carte_, ms);
  const uint8_t j = joueurActif();
  // Case de chaque joueur toujours visible ; celle du joueur qui doit lancer le dé respire
  for (int i = 0; i < nbParticipants_; i++) {
    uint16_t couleurs[noyau::Reseau::MAX_JOUEURS];
    int n = 0;
    for (int k = 0; k < nbParticipants_; k++) {
      if (positions_[k] != positions_[i]) continue;
      const int phase = ms % 1000;
      const bool respire = k == tour_ && etat_ == Etat::Lancer;
      couleurs[n++] = couleurJoueur(participants_[k], respire ? 60 + 195 * abs(phase - 500) / 500 : 255);
    }
    plateau::dessinerPions(image_, carte_.etape(positions_[i]), couleurs, n);
  }
  // Bord à la couleur du joueur qui doit agir : clignote tant qu'il n'a pas lancé le dé
  if (etat_ != Etat::Lancer || plateau::clignoteAllume(ms)) plateau::dessinerBord(image_, couleurJoueur(j));
  if (etat_ == Etat::Deplacer || etat_ == Etat::Reculer) {
    // Case à atteindre : couleur du joueur / blanc (les cases annoncées clignotent en orange) ;
    // sans téléphone : blanc / noir
    const uint16_t repos = j ? BLANC : NOIR;
    plateau::remplirCase(image_, carte_.etape(cible_), plateau::clignoteAllume(ms) ? couleurJoueur(j) : repos);
  } else if (etat_ == Etat::Gagne) {
    char texte[16];
    snprintf(texte, sizeof(texte), j ? "J%u GAGNE !" : "GAGNE !", j);
    toile_.setTextSize(2);
    const int16_t largeur = toile_.largeurTexte(texte) + 12, x = (noyau::Ecran::LARGEUR - largeur) / 2;
    toile_.fillRect(x, 50, largeur, 26, NOIR);
    toile_.drawRect(x, 50, largeur, 26, couleurJoueur(j));
    centrer(56, texte, couleurJoueur(j));
    toile_.setTextSize(1);
  }
  c_->ecran->envoyerImage(image_);
}
